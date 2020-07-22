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

#define _GNU_SOURCE
#include <stdio.h>		// for fprintf
#include <stdlib.h>		// for malloc
#include <unistd.h>		// for read() & write()
#include <errno.h>		// to check error in read() and write()
#include <fcntl.h>		// for O_WRONLY & O_RDONLY
#include <string.h>		// for strlen()
#include <sys/stat.h>	// for mkfifo()
#include <sys/types.h>	// for mkfifo()
#include <signal.h>		// for pthread_kill
#include <pthread.h>

#include <modal_pipe_server.h>

#define N_CH		16	// arbitrary sensible limit
#define N_CLIENT	16	// arbitrary sensible limit

#define STATE_INITIALIZED	 0
#define STATE_CONNECTED		 1
#define STATE_DISCONNECTED	-1

static int		running_flag[N_CH];			// each index set to 1 once a channel is running
static char*	channel_base_dir[N_CH];		// string containing base directory for each channel
static char*	request_path[N_CH];			// string containing request pipe path for each channel
static char*	control_path[N_CH];			// string containing control pipe path for each channel
static int		request_fd[N_CH];				// one request pipe per channel, store fd here
static int		control_fd[N_CH];				// one control pipe per channel, store fd here
static int		n_data_pipes[N_CH];			// counter of data pipes in each channel
static int		data_fd[N_CH][N_CLIENT];	// 2D array of all file descriptors for data pipes
static char*	data_path[N_CH][N_CLIENT];	// store path of each data pipe to check for duplicates
static int		client_state[N_CH][N_CLIENT]; // keep track as clients connect and disconnect

// callback function pointers
static void (*control_cb_func[N_CH])(int ch, char* string, int bytes);
static void (*request_cb_func[N_CH])(int ch, char* string, int bytes);

// local thread functions and one pthread id per channel
static void*		__request_listener_func(void* args);
static void*		__control_listener_func(void* args);
static pthread_t	request_thread[N_CH];
static pthread_t	control_thread[N_CH];


// dummy function to catch the USR1 signal
static void sigusr_cb(__attribute__((unused)) int sig)
{
	//fprintf(stderr, "sink thread received sigusr %d\n", sig);
	return;
}

// dummy function to catch sigpipe when client disconnects
static void sigpipe_handler(__attribute__((unused)) int signum)
{
	//printf("received sigpipe\n");
	return;
}


static void* __request_listener_func(void* context)
{
	char buf[256];
	int ch = (int)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction sigusr_action = {.sa_handler=sigusr_cb};
	sigaction(SIGUSR1, &sigusr_action, 0);

	while(running_flag[ch]){
		bytes_read = read(request_fd[ch], buf, sizeof(buf));
		if(bytes_read>0){
			// successful read, make a new data pipe
			pipe_server_create(ch, buf);
			// also inform the server via callback if it's been set
			if(request_cb_func[ch]) request_cb_func[ch](ch, buf, bytes_read);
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
	int ch = (int)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction sigusr_action = {.sa_handler=sigusr_cb};
	sigaction(SIGUSR1, &sigusr_action, 0);


	while(running_flag[ch]){
		bytes_read = read(control_fd[ch], buf, sizeof(buf));
		// if we got a valid read and callback exists, execute it
		if(bytes_read>0){
			if(control_cb_func[ch]) control_cb_func[ch](ch, buf, bytes_read);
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

	// parse flags (only one for now)
	int en_control = flags & SERVER_FLAG_EN_CONTROL_PIPE;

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
	if(mkdir(channel_base_dir[ch], S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH)){
		if(errno!=EEXIST){
			perror("Error in pipe_server_init_channel calling mkdir");
			return -1;
		}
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
	if(en_control){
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
	pthread_create(&request_thread[ch], &attr, __request_listener_func, (void*)ch);

	// optionally start the control thread
	if(en_control){
		pthread_create(&control_thread[ch], &attr, __control_listener_func, (void*)ch);
	}
	pthread_attr_destroy(&attr);

	return 0;
}


int pipe_server_create(int ch, const char* name)
{
	// sanity checks
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in pipe_server_create, channel should be between 0 & %d\n", N_CH);
		return -1;
	}
	if(!running_flag[ch]){
		fprintf(stderr, "ERROR in pipe_server_create, channel %d not initialized yet\n", ch);
		return -1;
	}

	// construct the string.
	char full_path[128];
	int len = sprintf(full_path, "%s%s", channel_base_dir[ch], name);
	if(len<0){
		perror("ERROR in pipe_server_create constructing path:");
		return -1;
	}
	len+=1; // add one to length to include the NULL character.

	// check if it was already open before making a new one
	for(int i=0; i<n_data_pipes[ch]; i++){
		if(strcmp(full_path,data_path[ch][i])==0){
			fprintf(stderr,"pipe %s already set up for ch: %d\n", full_path, ch);
			client_state[ch][i]=STATE_INITIALIZED;
			return 0;
		}
	}

	// make the new pipe in the file system
	// printf("making new fifo %s\n", full_path);
	if(mkfifo(full_path, 0666)){
		if(errno!=EEXIST){
			perror("ERROR in pipe_server_create calling mkfifo:");
			return -1;
		}
	}

	// open the pipe
	int fd = open(full_path, O_WRONLY);
	if(fd<0){
		perror("ERROR in pipe_server_create calling open:");
		return -1;
	}

	// save the path string to check against later
	data_path[ch][n_data_pipes[ch]] = malloc(len);
	if(data_path[ch][n_data_pipes[ch]]==NULL){
		perror("ERROR in pipe_server_create calling malloc:");
		return -1;
	}
	strcpy(data_path[ch][n_data_pipes[ch]],full_path);
	// save the file descriptor and bump the counter
	data_fd[ch][n_data_pipes[ch]] = fd;
	client_state[ch][n_data_pipes[ch]] = STATE_INITIALIZED;
	n_data_pipes[ch]++;
	return 0;
}




int pipe_server_set_control_cb(int ch, void (*func)(int ch, char* string, int bytes))
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	control_cb_func[ch]=func;
	return 0;
}


int pipe_server_set_request_cb(int ch, void (*func)(int ch, char* string, int bytes))
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	request_cb_func[ch]=func;
	return 0;
}


int pipe_server_send_to_channel(int ch, char* data, int bytes)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	// go through all open data pipes. Also write to disconnected pipes, the
	// buffers won't fill up, write will just return 0. Keep track of success
	// and failures in the connected flag array.
	for(int i=0; i<n_data_pipes[ch]; i++){
		// skip broken connections
		if(client_state[ch][i]==STATE_DISCONNECTED) continue;
		// try a write
		if(write(data_fd[ch][i], data, bytes)==bytes){
			// write was successfull, mark connection as true
			client_state[ch][i]=1;
		}
		else if(client_state[ch][i]==STATE_CONNECTED){
			// warn if write failed but was successful in the past
			fprintf(stderr,"Client %d disconnected from channel %d\n",i, ch);
			client_state[ch][i]=STATE_DISCONNECTED;
		}
	}
	return 0;
}


void pipe_server_close(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return;
	}

	// nothing to do if not running
	if(!running_flag[ch]) return;

	// signal the request and control flags to stop and disable callbacks
	running_flag[ch] = 0;
	n_data_pipes[ch] = 0;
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
	for(int i=0; i<n_data_pipes[ch]; i++){
		close(data_fd[ch][i]);
		data_fd[ch][i] = 0;
		remove(data_path[ch][i]);
		free(data_path[ch][i]);
		data_path[ch][i] = NULL;
		client_state[ch][i] = 0;
	}

	// free and close the root directory
	remove(channel_base_dir[ch]);
	free(channel_base_dir[ch]);
	channel_base_dir[ch] = NULL;

	return;
}



void pipe_server_close_all_channels(void)
{
	for(int i=0; i<N_CH; i++) pipe_server_close(i);
	return;
}

