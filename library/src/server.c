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

#define _GNU_SOURCE		// for pthread_timedjoin_np and possibly other things
#include <stdio.h>		// for fprintf
#include <stdlib.h>		// for malloc
#include <unistd.h>		// for read() & write()
#include <errno.h>		// to check error in read() and write()
#include <sys/ioctl.h>
#include <fcntl.h>		// for O_WRONLY & O_RDONLY
#include <string.h>		// for strlen()
#include <sys/stat.h>	// for mkfifo()
#include <sys/types.h>	// for mkfifo()
#include <signal.h>		// for pthread_kill
#include <pthread.h>
#include <limits.h>		// for PATH_MAX
#include <ftw.h>		// for file tree walk

#include <modal_pipe_server.h>
#include "misc.h"

// shorten these names to improve code readability
#define N_CH		PIPE_SERVER_MAX_CHANNELS
#define N_CLIENT	PIPE_SERVER_MAX_CLIENTS_PER_CH

static int		running_flag[N_CH];				// each index set to 1 once a channel is running
static char*	channel_base_dir[N_CH];			// string containing base directory for each channel
static char*	request_path[N_CH];				// string containing request pipe path for each channel
static char*	control_path[N_CH];				// string containing control pipe path for each channel
static int		request_fd[N_CH];				// one request pipe per channel, store fd here
static int		control_fd[N_CH];				// one control pipe per channel, store fd here
static int		n_clients[N_CH];				// counter of data pipes in each channel
static int		data_fd[N_CH][N_CLIENT];		// 2D array of all file descriptors for data pipes
static char*	data_path[N_CH][N_CLIENT];		// store path of each data pipe to check for duplicates
static char*	client_names[N_CH][N_CLIENT];	// store name of each client
static int		client_state[N_CH][N_CLIENT];	// keep track as clients connect and disconnect
static int		default_size[N_CH];				// 0 means use the kernel default, otherwise use this
static int		en_debug;						// set to 1 to enable debug prints

// callback function and context pointers
static server_control_cb*		control_cb_func[N_CH];
static server_request_cb*		request_cb_func[N_CH];
static server_disconnect_cb*	disconnect_cb_func[N_CH];
static void*					control_cb_context[N_CH];
static void*					request_cb_context[N_CH];
static void*					disconnect_cb_context[N_CH];

// local thread functions and one pthread id per channel
static void*		__request_listener_func(void* args);
static void*		__control_listener_func(void* args);
static pthread_t	request_thread[N_CH];
static pthread_t	control_thread[N_CH];


// dummy function to catch the USR1 signal
static void sigusr_cb(__attribute__((unused)) int sig)
{
	if(en_debug) printf("helper thread received sigusr %d\n", sig);
	return;
}

// dummy function to catch sigpipe when client disconnects
static void sigpipe_handler(__attribute__((unused)) int signum)
{
	if(en_debug) printf("received sigpipe\n");
	return;
}

static int __unlink_cb(const char *fpath, __attribute__((unused))const struct stat *sb, __attribute__((unused))int typeflag, __attribute__((unused))struct FTW *ftwbuf)
{
	int rv = remove(fpath);
	if(rv) perror(fpath);
	return rv;
}

static int __rmrf(char *path)
{
	return nftw(path, __unlink_cb, 64, FTW_DEPTH | FTW_PHYS);
}


static void* __request_listener_func(void* context)
{
	char buf[256];
	int ch = (long)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction sigusr_action = {.sa_handler=sigusr_cb};
	sigaction(SIGUSR1, &sigusr_action, 0);

	while(running_flag[ch]){
		bytes_read = read(request_fd[ch], buf, sizeof(buf));
		if(bytes_read>0){
			// successful read, make a new data pipe
			int client_id = pipe_server_add_client(ch, buf);
			// also inform the server via callback if it's been set
			if(client_id>=0 && request_cb_func[ch]) {
				request_cb_func[ch](ch, buf, bytes_read, client_id, request_cb_context[ch]);
			}
		}
		else if(bytes_read==0){
			// return of 0 means nobody is on the other end of the pipe
			// just sleep waiting for a client to start
			usleep(200000);
		}
		else{
			// actual error occured
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			perror("request listener read error:");
			usleep(500000); // must sleep or we go into loop when other end of the pipe is closed
		}
	}

	//printf("channel %d request thread closing\n", ch);
	return NULL;
}


static void* __control_listener_func(void* context)
{
	char buf[256];
	int ch = (long)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction sigusr_action = {.sa_handler=sigusr_cb};
	sigaction(SIGUSR1, &sigusr_action, 0);


	while(running_flag[ch]){
		bytes_read = read(control_fd[ch], buf, sizeof(buf));
		// if we got a valid read and callback exists, execute it
		if(bytes_read>0){
			if(control_cb_func[ch]) control_cb_func[ch](ch, buf, bytes_read, control_cb_context[ch]);
		}
		else if(bytes_read==0){
			// return of 0 means nobody is on the other end of the pipe
			// just sleep waiting for a client to start
			usleep(200000);
		}
		else{
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			perror("control listener read error:");
			usleep(500000); // sleep and try again
		}
	}

	//printf("channel %d control thread closing\n", ch);
	return NULL;
}


int pipe_server_init_channel(int ch, const char* dir, int flags)
{
	// sanity checks
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(running_flag[ch]){
		fprintf(stderr, "ERROR in %s, channel %d already running\n", __FUNCTION__, ch);
		return -1;
	}

	// validity checking
	int dirlen = strlen(dir);
	if(dirlen<1){
		fprintf(stderr, "ERROR in %s, empty directory string provided\n", __FUNCTION__);
		return -1;
	}
	if(dir[dirlen-1]!='/'){
		fprintf(stderr, "ERROR in %s, directory string should end in '/'\n", __FUNCTION__);
		return -1;
	}
	for(int i=0; i<N_CH; i++){
		if(channel_base_dir[i] && strcmp(dir,channel_base_dir[i])==0){
			fprintf(stderr,"ERROR in %s, %s already in use by channel %d\n", __FUNCTION__, dir, i);
			return -1;
		}
	}

	// turn of debug prints if requested
	if(flags & SERVER_FLAG_EN_DEBUG_PRINTS) en_debug = 1;

	// set up handler for sigpipe which occurs when client disconnects
	struct sigaction action;
	action.sa_handler = sigpipe_handler;
	sigemptyset (&action.sa_mask);
	action.sa_flags = 0;
	sigaction (SIGPIPE, &action, NULL);

	// duplicate the directory into local mem to save for later
	// also make request and control paths
	channel_base_dir[ch]=malloc(dirlen+1);
	strcpy(channel_base_dir[ch],dir);
	request_path[ch]=malloc(dirlen+1+7);
	strcpy(request_path[ch],dir);
	strcat(request_path[ch],"request");

	// make the directory for pipes to exist in
	if(_mkdir(channel_base_dir[ch])){
		fprintf(stderr, "Error in %s making directory\n", __FUNCTION__);
		return -1;
	}

	// make the request pipe
	if(mkfifo(request_path[ch], 0666)){
		if(errno!=EEXIST){
			perror("Error in pipe_server_init_channel calling mkfifo");
			return -1;
		}
	}
	// opening read only will block until something else opens the other end
	// so open read-write to avoid this even though we don't write to it
	request_fd[ch] = open(request_path[ch], O_RDWR);
	if(request_fd[ch]<0){
		perror("Error in pipe_server_init_channel opening request path");
		return -1;
	}

	// make the control pipe if enabled
	if(flags & SERVER_FLAG_EN_CONTROL_PIPE){
		// construct the string
		control_path[ch]=malloc(dirlen+1+7);
		strcpy(control_path[ch],dir);
		strcat(control_path[ch],"control");
		// make pipe
		if(mkfifo(control_path[ch], 0666)){
			if(errno!=EEXIST){
				perror("Error in pipe_server_init_channel calling mkfifo");
				return -1;
			}
		}
		// opening read only will block until something else opens the other end
		// so open read-write to avoid this even though we don't write to it
		control_fd[ch] = open(control_path[ch], O_RDWR);
		if(control_fd[ch]<0){
			perror("Error in pipe_server_init_channel opening control path");
			return -1;
		}
	}
	else{
		control_path[ch]=NULL;
		control_fd[ch]=0;
	}

	// flag everything as initialized and start the request thread
	running_flag[ch] = 1;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
	pthread_create(&request_thread[ch], &attr, __request_listener_func, (void*)(long)ch);

	// optionally start the control thread
	if(flags & SERVER_FLAG_EN_CONTROL_PIPE){
		pthread_create(&control_thread[ch], &attr, __control_listener_func, (void*)(long)ch);
	}
	pthread_attr_destroy(&attr);

	return 0;
}


int pipe_server_add_client(int ch, const char* name)
{
	int new_client_id = -1;

	// sanity checks
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH);
		return -1;
	}
	if(!running_flag[ch]){
		fprintf(stderr, "ERROR in %s, channel %d not initialized yet\n", __FUNCTION__, ch);
		return -1;
	}

	// check if client already exists before making a new one
	for(int i=0; i<n_clients[ch]; i++){
		if(strcmp(name, client_names[ch][i])==0){
			if(client_state[ch][i]!=CLIENT_DISCONNECTED){
				fprintf(stderr, "ERROR, can't add client %s to channel %d, already connected\n", name, ch);
				return -1;
			}
			if(en_debug) printf("client %s (id %d) reconnecting to channel %d\n", name, i, ch);
			new_client_id = i;
		}
	}

	// construct the string.
	char full_path[PATH_MAX];
	int len = sprintf(full_path, "%s%s", channel_base_dir[ch], name);
	if(len<0){
		perror("ERROR in pipe_server_add_client constructing path:");
		return -1;
	}
	len+=1; // add one to length to include the NULL character.


	// make the new pipe in the file system
	// printf("making new fifo %s\n", full_path);
	if(mkfifo(full_path, 0666)){
		if(errno!=EEXIST){
			perror("ERROR in pipe_server_add_client calling mkfifo:");
			return -1;
		}
	}

	// open the pipe
	int fd = open(full_path, O_WRONLY);
	if(fd<0){
		perror("ERROR in pipe_server_add_client calling open:");
		return -1;
	}

	// if this is a new client (not reconnecting) set up new id and name
	if(new_client_id<0){
		new_client_id = n_clients[ch];

		// save the path string to check against later
		data_path[ch][new_client_id] = malloc(len);
		if(data_path[ch][new_client_id]==NULL){
			perror("ERROR in pipe_server_add_client calling malloc:");
			return -1;
		}
		strcpy(data_path[ch][new_client_id],full_path);

		// save client name and incement n_client counter
		client_names[ch][new_client_id] = malloc(strlen(name)+1);
		strcpy(client_names[ch][new_client_id], name);
		n_clients[ch]++;
	}

	// save the file descriptor and bump the counter
	data_fd[ch][new_client_id] = fd;
	client_state[ch][new_client_id] = CLIENT_INITIALIZED;

	// set default pipe size if set
	if(default_size[ch]>0){
		pipe_server_set_pipe_size(ch, new_client_id, default_size[ch]);
	}

	return new_client_id;
}


int pipe_server_set_default_pipe_size(int ch, int size_bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(size_bytes<0){
		fprintf(stderr, "ERROR in %s, size_bytes must be >=0\n", __FUNCTION__);
		return -1;
	}
	if(size_bytes>(256*1024*1024)){
		fprintf(stderr, "WARNING in %s, trying to set default pipe size >256MiB probably won't work\n", __FUNCTION__);
	}
	default_size[ch] = size_bytes;
	return 0;
}


int pipe_server_bytes_in_pipe(int ch, int client_id)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client_id should be between 0 & %d\n", __FUNCTION__, N_CLIENT-1);
		return -1;
	}
	if(!data_fd[ch][client_id]){
		fprintf(stderr, "ERROR in %s, channel %d client %d not initialized yet\n", __FUNCTION__, ch, client_id);
		return -1;
	}

	int n_bytes;
	if(ioctl(data_fd[ch][client_id], FIONREAD, &n_bytes)){
		perror("ERROR in pipe_client_bytes_in_pipe");
		return -1;
	}
	return n_bytes;
}


int pipe_server_get_pipe_size(int ch, int client_id)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client_id should be between 0 & %d\n", __FUNCTION__, N_CLIENT-1);
		return -1;
	}
	if(!data_fd[ch][client_id]){
		fprintf(stderr, "ERROR in %s, channel %d client %d not initialized yet\n", __FUNCTION__, ch, client_id);
		return -1;
	}
	return fcntl(data_fd[ch][client_id], F_GETPIPE_SZ);
}


int pipe_server_set_pipe_size(int ch, int client_id, int size_bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client_id should be between 0 & %d\n", __FUNCTION__, N_CLIENT-1);
		return -1;
	}
	if(!data_fd[ch][client_id]){
		fprintf(stderr, "ERROR in %s, channel %d client %d not initialized yet\n", __FUNCTION__, ch, client_id);
		return -1;
	}

	errno = 0;
	int new_size = fcntl(data_fd[ch][client_id], F_SETPIPE_SZ, size_bytes);
	if(new_size<size_bytes){
		perror("ERROR failed to set pipe size");
		if(errno == EPERM){
			fprintf(stderr, "You may need to be root to make a pipe that big\n");
		}
		// if fcntl fails, it may return 0 instead of the actual size, so fetch
		// the new size and return that instead.
		return pipe_server_get_pipe_size(ch, client_id);
	}
	// if fcntl was successful it returned the new size in bytes, so return it
	return new_size;
}


int pipe_server_set_control_cb(int ch, server_control_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	control_cb_context[ch] = context;
	control_cb_func[ch] = cb;
	return 0;
}


int pipe_server_set_request_cb(int ch, server_request_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	request_cb_context[ch] = context;
	request_cb_func[ch] = cb;
	return 0;
}


int pipe_server_set_disconnect_cb(int ch, server_disconnect_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	disconnect_cb_context[ch] = context;
	disconnect_cb_func[ch] = cb;
	return 0;
}


int pipe_server_send_to_channel(int ch, char* data, int bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(bytes<=0){
		fprintf(stderr, "ERROR in %s, bytes to send must be >=0\n", __FUNCTION__);
		return -1;
	}
	// go through all open data pipes. Also write to disconnected pipes, the
	// buffers won't fill up, write will just return 0. Keep track of success
	// and failures in the connected flag array.
	for(int i=0; i<n_clients[ch]; i++){
		pipe_server_send_to_client(ch, i, data, bytes);
	}
	return 0;
}


int pipe_server_send_to_client(int ch, int client_id, char* data, int bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client_id should be between 0 & %d\n", __FUNCTION__, N_CLIENT-1);
		return -1;
	}

	// client has disconnected, nothing to write.
	if(client_state[ch][client_id] == CLIENT_DISCONNECTED) return CLIENT_DISCONNECTED;

	// try a write
	int result = write(data_fd[ch][client_id], data, bytes);

	// optional debug prints
	if(en_debug){
		fprintf(stderr, "write to ch: %d id: %d result: %d errno: %d\n", ch, client_id, result, errno);
		if(result!=bytes) perror("write error");
		fprintf(stderr, "client state is %d\n", client_state[ch][client_id]);
	}

	// decide the state of the client from the write value
	if(result==bytes){
		// write was successfull, mark client as connected
		client_state[ch][client_id] = CLIENT_CONNECTED;
		return 0;
	}

	// partial write, TODO figure out better way to handle this,
	// maybe keep writing in a loop?
	if(result>0){
		fprintf(stderr, "ERROR in %s, tried to write %d bytes but write returned %d\n", __FUNCTION__, bytes, result);
		return -1;
	}

	// if we got here, write threw a real error, most likely client disconnected
	// TODO it's possible the CLIENT_INITIALIZED check should be replaced by a time
	// since initialization since the client may just still be opening the pipe for read
	if( client_state[ch][client_id] == CLIENT_CONNECTED ||
		client_state[ch][client_id] == CLIENT_INITIALIZED){

		if(en_debug){
			fprintf(stderr,"Client %s (id %d) disconnected from channel %d\n", \
									client_names[ch][client_id], client_id, ch);
		}

		client_state[ch][client_id] = CLIENT_DISCONNECTED;
		// delete the pipe indicating to other clients they can request this name
		data_fd[ch][client_id]=0;
		remove(data_path[ch][client_id]);
		// call disconnect cb if user has set one
		if(disconnect_cb_func[ch]!=NULL){
			disconnect_cb_func[ch](ch, client_id, client_names[ch][client_id], disconnect_cb_context[ch]);
		}
	}
	return -1;
}


int pipe_server_get_client_state(int ch, int client_id)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client_id should be between 0 & %d\n", __FUNCTION__, N_CLIENT-1);
		return -1;
	}

	return client_state[ch][client_id];
}


int pipe_server_get_num_clients(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	return n_clients[ch];
}


int pipe_server_get_client_id_from_name(int ch, char* name)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(name==NULL){
		fprintf(stderr, "ERROR in %s, received NULL pointer\n", __FUNCTION__);
		return -1;
	}

	for(int i=0; i<n_clients[ch]; i++){
		if(strcmp(name, client_names[ch][i])==0){
			return i;
		}
	}
	return -1;
}


char* pipe_server_get_client_name_from_id(int ch, int client_id)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return NULL;
	}
	if(client_id<0 || client_id>=N_CLIENT){
		fprintf(stderr, "ERROR in %s, client id must be >=0\n", __FUNCTION__);
		return NULL;
	}

	// easy check, requested an impossible client id
	if(client_id >= n_clients[ch]){
		return NULL;
	}

	return client_names[ch][client_id];
}


void pipe_server_close_channel(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return;
	}

	// nothing to do if not running
	if(!running_flag[ch]) return;

	// signal the request and control flags to stop and disable callbacks
	running_flag[ch] = 0;
	n_clients[ch] = 0;
	control_cb_func[ch] = NULL;
	request_cb_func[ch] = NULL;

	// send signal to request thread, this is just to make the blocking read quit
	pthread_kill(request_thread[ch], SIGUSR1);

#ifdef __ANDROID__
	errno = pthread_join(request_thread[ch], NULL);
#else
	// do a timed join, 1 second timeout
	struct timespec thread_timeout;
	clock_gettime(CLOCK_REALTIME, &thread_timeout);
	thread_timeout.tv_sec += 1;
	errno = pthread_timedjoin_np(request_thread[ch], NULL, &thread_timeout);
#endif
	if(errno==ETIMEDOUT){
		fprintf(stderr, "WARNING, %s timed out joining request thread\n", __FUNCTION__);
	}

	// cleanup request thread stuff
	close(request_fd[ch]);
	remove(request_path[ch]);
	free(request_path[ch]);
	request_path[ch] = NULL;
	request_thread[ch] = 0;

	// join control thread too if it was enabled
	if(control_thread[ch]){
		pthread_kill(control_thread[ch], SIGUSR1);

#ifdef __ANDROID__
		errno = pthread_join(control_thread[ch], NULL);
#else
		clock_gettime(CLOCK_REALTIME, &thread_timeout);
		thread_timeout.tv_sec += 1;
		errno = pthread_timedjoin_np(control_thread[ch], NULL, &thread_timeout);
#endif
		if(errno==ETIMEDOUT){
			fprintf(stderr, "WARNING, %s timed out joining request thread\n", __FUNCTION__);
		}
		// cleanup control pipe stuff
		close(control_fd[ch]);
		remove(control_path[ch]);
		free(control_path[ch]);
		control_path[ch] = NULL;
		control_thread[ch] = 0;
	}

	// close the data pipes
	for(int i=0; i<n_clients[ch]; i++){
		close(data_fd[ch][i]);
		data_fd[ch][i] = 0;
		free(data_path[ch][i]);
		data_path[ch][i] = NULL;
		free(client_names[ch][i]);
		client_names[ch][i] = NULL;
		client_state[ch][i] = CLIENT_UNINITIALIZED;
	}

	// free and close the root directory
	__rmrf(channel_base_dir[ch]);
	free(channel_base_dir[ch]);
	channel_base_dir[ch] = NULL;

	return;
}



void pipe_server_close_all_channels(void)
{
	for(int i=0; i<N_CH; i++) pipe_server_close_channel(i);
	return;
}

