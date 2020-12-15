/*******************************************************************************
 * Copyright 2020 ModalAI Inc.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * 4. The Software is used solely in conjunction with devices provided by
 *    ModalAI Inc.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 ******************************************************************************/

#define _GNU_SOURCE // for pthread_timed_join, F_GETPIPE_SZ, and F_SETPIPE_SZ
#include <stdio.h>	// for fprintf
#include <unistd.h>	// for read() & write()
#include <errno.h>	// to check error in read() and write()
#include <sys/ioctl.h>
#include <fcntl.h>	// for O_WRONLY & O_RDONLY
#include <string.h>	// for strlen()
#include <stdlib.h>	// for malloc
#include <pthread.h>
#include <signal.h>	// for pthread_kill
#include <limits.h>	// for PATH_MAX

#include <modal_pipe_client.h>
#include "misc.h"

// shorten the name of PIPE_CLIENT_MAX_CHANNELS to improve code readability
#define N_CH		PIPE_CLIENT_MAX_CHANNELS
// sensible limit on number of duplicate names per client
#define MAX_NAMES	8

static int running_flag[N_CH];	// each index set to 1 once a channel is running
static int data_fd[N_CH];		// this is the file descriptor to read data from
static int control_fd[N_CH];	// one control pipe per channel, store fd here
static char* buf[N_CH];			// read buffers on heap
static int buf_lens[N_CH];		// length of read buffers
static char data_path[N_CH][PATH_MAX];	// path to data pipe
static int en_debug;			// set to 1 to enable debug prints

// user callback functions and the context pointers to be passed back
static client_simple_cb*	simple_cb_func[N_CH];
static client_camera_cb*	camera_cb_func[N_CH];
static client_pc_cb*		pc_cb_func[N_CH];
static void*				helper_cb_context[N_CH];

// helper threads
static pthread_t	helper_thread_id[N_CH];	// one helper pthread per channel
static int			helper_enabled[N_CH];	// flag to indicate if we started a helper thread


// dummy function to catch the USR1 signal
static void sigusr_cb(__attribute__((unused)) int sig)
{
	if(en_debug) printf("helper thread received sigusr %d\n", sig);
	return;
}


// function for simple helper thread
static void* simple_helper_func(void* context)
{
	int ch = (long)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction action;
	action.sa_handler = sigusr_cb;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;
	sigaction(SIGUSR1, &action, NULL);

	while(running_flag[ch]){
		// read from pipe and immediately pass to user callback
		bytes_read = read(data_fd[ch], buf[ch], buf_lens[ch]);
		if(!running_flag[ch]) return NULL;
		// do a little error handling so the user doesn't have to.
		if(bytes_read<=0){
			if(en_debug){
				printf("read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
			}
			// caught an interrupt signal, exit thread
			if(errno==EINTR) return NULL;
			// server disconnected or some other unexpected error
			// sleep before trying again so we don't spin
			usleep(500000);
		}
		// call user callback if set
		if(simple_cb_func[ch]) simple_cb_func[ch](ch, buf[ch], bytes_read, helper_cb_context[ch]);
	}

	if(en_debug){
		printf("Exiting simple helper thread for channel %d cleanly\n", ch);
	}

	return NULL;
}


// function for camera helper thread
static void* camera_helper_func(void* context)
{
	int ch = (long)context;
	camera_image_metadata_t meta;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction action;
	action.sa_handler = sigusr_cb;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;
	sigaction(SIGUSR1, &action, NULL);

	// keep reading the pipe untill running flag tells us to stop
	while(running_flag[ch]){
		// first read the metadata
		bytes_read = read(data_fd[ch], &meta, sizeof(camera_image_metadata_t));
		if(!running_flag[ch]) return NULL;
		if(bytes_read != sizeof(camera_image_metadata_t)){
			if(errno==EINTR) return NULL; // caught the interrupt signal (ctrl-c), exit loop
			if(en_debug){
				printf("read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
			}
			return NULL;
		}

		// validate the packet magic number
		if(meta.magic_number != CAMERA_MAGIC_NUMBER){
			fprintf(stderr, "ERROR: invalid metadata, magic number=%d, expected %d, aborting\n", meta.magic_number, CAMERA_MAGIC_NUMBER);
			return NULL;
		}

		// also check that the size makes sense since we are about to allocate
		// size_bytes on the heap and this could go wrong
		if(meta.size_bytes > (meta.width*meta.height*10)){
			fprintf(stderr, "ERROR: received unreasonably large camera frame size, aborting\n");
			return NULL;
		}

		// allocate a buffer for the frame if it's not allocated already
		if(buf[ch] == NULL){
			buf_lens[ch] = meta.size_bytes;
			buf[ch] = malloc(meta.size_bytes);
			if(buf[ch]==NULL){
				perror("ERROR allocating memory for image buffer");
				return NULL;
			}
		}

		// Realloc more memory if the frame size grew
		if(buf_lens[ch]<meta.size_bytes){
			buf[ch] = realloc(buf[ch], meta.size_bytes);
			if(buf[ch]==NULL){
				perror("ERROR reallocating memory for image buffer");
				printf("requested frame buffer was %d bytes\n", meta.size_bytes);
				return NULL;
			}
			buf_lens[ch] = meta.size_bytes;
		}

		// now read the frame, this may take multiple reads, for example stereo
		// frames may come in left, then right. YUV color images may come in as
		// Y first, followed by the UV bytes. This should only take 1 or 2 reads
		// if ther server makes 1 or 2 writes. Try 10 times to be sure.
		int total_read = 0;
		for(int i=0;i<10;i++){
			bytes_read = read(data_fd[ch], buf[ch]+total_read, meta.size_bytes-total_read);
			if(!running_flag[ch]) return NULL;
			if(bytes_read <= 0){
				if(errno==EINTR) return NULL; // caught the interrupt signal (ctrl-c), exit loop
				if(en_debug){
					printf("read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
				}
				return NULL;
			}
			total_read += bytes_read;
			if(total_read == meta.size_bytes) break;
		}

		// check if we failed to read enough bytes after 10 attempts
		if(total_read != meta.size_bytes){
			fprintf(stderr, "ERROR: only read %d bytes in camera frame, expected %d\n", meta.size_bytes, total_read);
			return NULL;
		}

		// execute user's callback if enabled
		if(camera_cb_func[ch]){
			camera_cb_func[ch](ch, meta, buf[ch], helper_cb_context[ch]);
		}
	}
	return NULL;
}


// function for point_cloud helper thread
static void* point_cloud_helper_func(void* context)
{
	int ch = (long)context;
	int bytes_read;
	point_cloud_metadata_t meta;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction action;
	action.sa_handler = sigusr_cb;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;
	sigaction(SIGUSR1, &action, NULL);

	while(running_flag[ch]){
		// first read the metadata
		bytes_read = read(data_fd[ch], &meta, sizeof(point_cloud_metadata_t));
		if(!running_flag[ch]) return NULL;
		if(bytes_read != sizeof(point_cloud_metadata_t)){
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			fprintf(stderr, "read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
			return NULL; // TODO more robust error handling
		}

		// validate the packet
		if(meta.magic_number != POINT_CLOUD_MAGIC_NUMBER){
			fprintf(stderr, "invalid metadata, magic number=%d, expected %d\n", meta.magic_number, POINT_CLOUD_MAGIC_NUMBER);
			return NULL; // TODO more robust error handling
		}

		// now read the data
		bytes_read = read(data_fd[ch], buf[ch], meta.n_points*12);
		if(bytes_read != (int)meta.n_points*12){
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			fprintf(stderr, "read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
			return NULL; // TODO more robust error handling
		}

		// execute user's callback if enabled
		if(pc_cb_func[ch]){
			pc_cb_func[ch](ch, meta, (float*)buf[ch], helper_cb_context[ch]);
		}
	}

	return NULL;
}


static int exists(char* path){
	// file exists
	if(access(path, F_OK ) != -1 ) return 1;
	// file doesn't exist
	return 0;
}


int pipe_client_init_channel(int ch, char* dir, const char* name, int flags, int buf_len)
{
	// sanity checks
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return PIPE_ERROR_INVALID_ARG;
	}
	if(running_flag[ch]){
		fprintf(stderr, "ERROR in %s, channel %d already running\n", __FUNCTION__, ch);
		return PIPE_ERROR_INVALID_ARG;
	}
	if(    (flags & EN_PIPE_CLIENT_SIMPLE_HELPER) \
		&& (flags & EN_PIPE_CLIENT_CAMERA_HELPER) \
		&& (flags & EN_PIPE_CLIENT_POINT_CLOUD_HELPER)){
		fprintf(stderr, "ERROR in %s, can't enable multiple helpers\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}
	// helper specific sanity checks
	if((flags & EN_PIPE_CLIENT_SIMPLE_HELPER) && (buf_len<1)){
		fprintf(stderr, "ERROR in %s, buffer length should be >0\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}
	if((flags & EN_PIPE_CLIENT_POINT_CLOUD_HELPER) && (buf_len<1)){
		fprintf(stderr, "ERROR in %s, buffer length should be >0\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}

	// turn on debugging if requested
	if(flags & EN_PIPE_CLIENT_DEBUG_PRINTS) en_debug = 1;

	// validity checking
	int dirlen = strlen(dir);
	if(dirlen<1){
		fprintf(stderr, "ERROR in %s, empty directory string provided\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}
	if(dir[dirlen-1]!='/'){
		fprintf(stderr, "ERROR in %s, directory string should end in '/'\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}
	int namelen = strlen(name);
	if(namelen<1){
		fprintf(stderr, "ERROR in %s, empty name string provided\n", __FUNCTION__);
		return PIPE_ERROR_INVALID_ARG;
	}

	// construct request and control paths
	char request_path[dirlen+1+7];
	strcpy(request_path,dir);
	strcat(request_path,"request");
	char control_path[dirlen+1+7];
	strcpy(control_path,dir);
	strcat(control_path,"control");

	// Check server is online by seeing if request pipe exists
	if(!exists(request_path)) return PIPE_ERROR_SERVER_NOT_AVAILABLE;

	// find next index open for that name. e/g/ client0, client1, client2...
	// up to MAX_NAMES
	int i;
	char newpath[PATH_MAX];
	char newname[PATH_MAX];
	int  newname_len=0;
	for(i=0;i<MAX_NAMES;i++){
		sprintf(newpath,"%s%s%d",dir,name,i);
		newname_len = sprintf(newname,"%s%d",name,i);
		// skip this index and move onto the next (i++)
		if(exists(newpath)) continue;
		// name with this index doesn't exist yet, good, use it!
		else{
			strcpy(data_path[ch],newpath);
			break;
		}
	}

	// error if we quit the for loop without finding an open name
	if(i>=MAX_NAMES) return PIPE_ERROR_REACHED_MAX_NAME_INDEX;

	// first send request with desired name
	int request_pipe_fd = open(request_path, O_WRONLY);
	if(request_pipe_fd<0){
		perror("ERROR in pipe_client_init_channel opening request pipe:");
		return PIPE_ERROR_FILE_IO;
	}
	if(write(request_pipe_fd, newname, newname_len+1)!=(newname_len+1)){
		perror("ERROR in pipe_client_init_channel writing to request pipe");
		return PIPE_ERROR_FILE_IO;
	}
	close(request_pipe_fd);

	// open the control pipe while we wait for server to service the request
	control_fd[ch] = open(control_path, O_WRONLY);
	if(control_fd[ch]<0){
		if(errno==ENOENT){
			// no problem if control doesn't exist. server just never enabled it
			control_fd[ch]=0;
		}
		else{
			perror("ERROR in pipe_client_init_channel opening control pipe");
			return PIPE_ERROR_FILE_IO;
		}
	}

	// wait for new pipe to be created by the server
	// timeout after 1 second
	const int attempts = 100;
	int open_ctr=0;
	while(1){
		data_fd[ch] = open(data_path[ch], O_RDONLY);
		if(data_fd[ch]>0) break;
		if(open_ctr>attempts){
			if(control_fd[ch]){
				close(control_fd[ch]);
				control_fd[ch] = 0;
			}
			return PIPE_ERROR_TIMEOUT;
		}
		open_ctr++;
		usleep(1000000/attempts);
	}
	if(en_debug) printf("connected after %d attempt(s)\n", open_ctr+1);

	// all initialized now!
	running_flag[ch] = 1;

	// make a pthread attribute for helper threads
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);

	// start helper threads if requested and allocate buffers where necessary
	if((flags & EN_PIPE_CLIENT_SIMPLE_HELPER)){
		buf[ch] = malloc(buf_len);
		buf_lens[ch] = buf_len;
		pthread_create(&helper_thread_id[ch], &attr, simple_helper_func, (void*)(long)ch);
		helper_enabled[ch] = 1;
	}
	else if((flags & EN_PIPE_CLIENT_CAMERA_HELPER)){
		// no need to allocate a buffer for camera, helper, it will do that
		// itself based on the camera metadata it receives.
		pthread_create(&helper_thread_id[ch], &attr, camera_helper_func, (void*)(long)ch);
		helper_enabled[ch] = 1;
	}
	else if((flags & EN_PIPE_CLIENT_POINT_CLOUD_HELPER)){
		buf[ch] = malloc(buf_len);
		buf_lens[ch] = buf_len;
		pthread_create(&helper_thread_id[ch], &attr, point_cloud_helper_func, (void*)(long)ch);
		helper_enabled[ch] = 1;
	}
	else{
		// no helper enabled!!
		helper_enabled[ch] = 0;
	}
	pthread_attr_destroy(&attr);

	return 0;
}


void pipe_client_print_error(int e)
{
	if(e == PIPE_ERROR_SERVER_NOT_AVAILABLE){
		fprintf(stderr, "Server not available\n");
	}
	else if(e == PIPE_ERROR_REACHED_MAX_NAME_INDEX){
		fprintf(stderr, "ERROR: Reached maximum number of clients with the same name\n");
	}
	else if(e == PIPE_ERROR_FILE_IO){
		fprintf(stderr, "ERROR: File IO\n");
	}
	else if(e == PIPE_ERROR_TIMEOUT){
		fprintf(stderr, "ERROR: timeout waiting for server\n");
	}
	else if(e == PIPE_ERROR_OTHER){
		fprintf(stderr, "ERROR: other\n");
	}
	else if(e == PIPE_ERROR_INVALID_ARG){
		fprintf(stderr, "ERROR: Invalid Argument\n");
	}
	// note, there is no final else here so that the client can call this
	// function even when there is no error and nothing will print out.
	return;
}


int pipe_client_construct_full_path(char* in, char* out)
{
	if(in==NULL || out==NULL){
		fprintf(stderr, "ERROR in %s, received NULL pointer\n", __FUNCTION__);
		return -1;
	}

	int len = strlen(in);

	// TODO test for more edge cases
	if(len<1){
		fprintf(stderr, "ERROR in %s, recevied empty string\n", __FUNCTION__);
		return -1;
	}
	if(len==1 && in[0]=='/'){
		fprintf(stderr, "ERROR in %s, pipe path can't just be root '/'\n", __FUNCTION__);
		return -1;
	}

	// if user didn't provide a full path starting with '/' then prepend the
	// default path and write out, recording the new length.
	if(in[0]!='/'){
		len = sprintf(out,"%s%s", MODAL_PIPE_DEFAULT_BASE_DIR, in);
	}
	// otherwise just write out the full path provided
	else len = sprintf(out,"%s", in);

	// make sure the path ends in '/' since it should be a directory
	if(out[len-1]!='/'){
		out[len]='/';
		out[len+1]=0;
	}

	return 0;
}


int pipe_client_bytes_in_pipe(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(!data_fd[ch]){
		fprintf(stderr, "ERROR in %s, channel %d not initialized yet\n", __FUNCTION__, ch);
		return -1;
	}

	int n_bytes;
	if(ioctl(data_fd[ch], FIONREAD, &n_bytes)){
		perror("ERROR in pipe_client_bytes_in_pipe");
		return -1;
	}
	return n_bytes;
}


int pipe_client_get_pipe_size(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(!data_fd[ch]){
		fprintf(stderr, "ERROR in %s, channel %d not initialized yet\n", __FUNCTION__, ch);
		return -1;
	}
	return fcntl(data_fd[ch], F_GETPIPE_SZ);
}


int pipe_client_set_pipe_size(int ch, int size_bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(!data_fd[ch]){
		fprintf(stderr, "ERROR in %s, channel %d not initialized yet\n", __FUNCTION__, ch);
		return -1;
	}

	errno = 0;
	int new_size = fcntl(data_fd[ch], F_SETPIPE_SZ, size_bytes);
	if(new_size<size_bytes){
		perror("ERROR failed to set pipe size");
		if(errno == EPERM){
			fprintf(stderr, "You may need to be root to make a pipe that big\n");
		}
		// if fcntl fails, it may return 0 instead of the actual size, so fetch
		// the new size and return that instead.
		return pipe_client_get_pipe_size(ch);
	}
	// if fcntl was successful it returned the new size in bytes, so return it
	return new_size;
}


int pipe_client_set_simple_helper_cb(int ch, client_simple_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	helper_cb_context[ch] = context;
	simple_cb_func[ch] = cb;
	return 0;
}


int pipe_client_set_camera_helper_cb(int ch, client_camera_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	helper_cb_context[ch] = context;
	camera_cb_func[ch] = cb;
	return 0;
}


int pipe_client_set_point_cloud_helper_cb(int ch, client_pc_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	helper_cb_context[ch] = context;
	pc_cb_func[ch] = cb;
	return 0;
}


int pipe_client_get_fd(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(data_fd[ch]<=0){
		fprintf(stderr, "ERROR in %s, channel not initialized yet\n", __FUNCTION__);
		return -1;
	}
	return data_fd[ch];
}


int pipe_client_send_control_cmd(int ch, char* cmd)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(control_fd[ch]==0){
		fprintf(stderr, "ERROR in %s, channel not initialized yet\n", __FUNCTION__);
		return -1;
	}
	int len = strlen(cmd)+1;
	if(write(control_fd[ch], cmd, len)!=len){
		perror("ERROR writing to control pipe");
		return -1;
	}
	return 0;
}


int pipe_client_send_control_cmd_bytes(int ch, char* data, int bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(control_fd[ch]==0){
		fprintf(stderr, "ERROR in %s, channel not initialized yet\n", __FUNCTION__);
		return -1;
	}
	if(write(control_fd[ch], data, bytes)!=bytes){
		perror("ERROR writing to control pipe");
		return -1;
	}
	return 0;
}


void pipe_client_close_channel(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return;
	}

	// nothing to do if not running
	if(!running_flag[ch]) return;

	// signal to stop running and disable callback
	running_flag[ch]		= 0;
	simple_cb_func[ch]		= NULL;
	camera_cb_func[ch]		= NULL;
	pc_cb_func[ch]			= NULL;
	helper_cb_context[ch]	= NULL;

	// if helper thread is running, quit it
	if(helper_enabled[ch]){
		// send signal to thread, this is just to make the blocking read quit
		if(en_debug) printf("sending SIGUSR1 to stop blocking reads in helper%d\n", ch);
		pthread_kill(helper_thread_id[ch], SIGUSR1);

		if(en_debug) printf("trying to join helper thread channel %d\n", ch);

#ifdef __ANDROID__
		errno = pthread_join(helper_thread_id[ch], NULL);
#else
		// do a timed join, 1 second timeout
		struct timespec thread_timeout;
		clock_gettime(CLOCK_REALTIME, &thread_timeout);
		thread_timeout.tv_sec += 1;
		errno = pthread_timedjoin_np(helper_thread_id[ch], NULL, &thread_timeout);
#endif
		if(errno==ETIMEDOUT){
			fprintf(stderr, "WARNING, %s timed out joining read thread\n", __FUNCTION__);
		}

		// thread joined, turn off the flag
		helper_enabled[ch] = 0;
	}

	// free the read buffer if allocated
	if(buf[ch] != NULL){
		if(en_debug) printf("freeing buffer for client channel %d\n", ch);
		free(buf[ch]);
		buf[ch] = NULL;
		buf_lens[ch] = 0;
	}

	// clean everything up
	if(en_debug) printf("closing FDs for client channel %d\n", ch);
	helper_thread_id[ch]=0;
	close(data_fd[ch]);
	data_fd[ch] = 0;
	close(control_fd[ch]);
	control_fd[ch] = 0;

	// remove the data pipe from the file system. This indicates to any other
	// clients that the data pipe name is now free to use
	remove(data_path[ch]);

	return;
}


void pipe_client_close_all(void)
{
	for(int i=0; i<N_CH; i++) pipe_client_close_channel(i);
	return;
}


