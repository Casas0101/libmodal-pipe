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
#include <stdio.h>	// for fprintf
#include <unistd.h>	// for read() & write()
#include <errno.h>	// to check error in read() and write()
#include <fcntl.h>	// for O_WRONLY & O_RDONLY
#include <string.h>	// for strlen()
#include <stdlib.h>	// for malloc
#include <pthread.h>
#include <signal.h>	// for pthread_kill

#include <modal_pipe_client.h>
#include "misc.h"

#define N_CH	16	// arbitrary sensible limit

static int running_flag[N_CH];	// each index set to 1 once a channel is running
static int data_fd[N_CH];		// this is the file descriptor to read data from
static int control_fd[N_CH];	// one control pipe per channel, store fd here
static char* buf[N_CH];			// read buffers on heap
static int buf_lens[N_CH];		// length of read buffers

// user callback functions
static void (*data_cb_func[N_CH])(int ch, char* data, int bytes);

// helper threads
static void*		__read_listener_func(void* context);
static pthread_t	read_listener_thread[N_CH];	// one request pthread per channel



// dummy function to catch the USR1 signal
static void sigusr_cb(__attribute__((unused)) int sig)
{
	//fprintf(stderr, "sink thread received sigusr %d\n", sig);
	return;
}


// helper thread
static void* __read_listener_func(void* context)
{
	int ch = (long)context;
	int bytes_read;

	// catch the SIGUSR1 signal which we use to quit the blocking read
	struct sigaction sigusr_action = {.sa_handler=sigusr_cb};
	sigaction(SIGUSR1, &sigusr_action, 0);

	while(running_flag[ch]){
		bytes_read = read(data_fd[ch], buf[ch], buf_lens[ch]);
		if(bytes_read<=0){
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			fprintf(stderr, "read returned %d, errno: %d, server likely disconnected\n", bytes_read, errno);
			usleep(500000); // sleep and try again
		}
		else if(data_cb_func[ch]) data_cb_func[ch](ch, buf[ch], bytes_read);
	}

	//printf("client channel %d helper thread exiting cleanly\n", ch);
	return NULL;
}


int pipe_client_init_channel(int ch, char* dir, const char* name, int en_helper, int buf_len)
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
	if(buf_len<1){
		fprintf(stderr, "ERROR in %s, buffer length should be >0\n", __FUNCTION__);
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
	int namelen = strlen(name);
	if(namelen<1){
		fprintf(stderr, "ERROR in %s, empty name string provided\n", __FUNCTION__);
		return -1;
	}

	// construct request and data path names
	char request_path[dirlen+1+7];
	strcpy(request_path,dir);
	strcat(request_path,"request");
	char control_path[dirlen+1+7];
	strcpy(control_path,dir);
	strcat(control_path,"control");
	char data_path[dirlen+namelen+1];
	strcpy(data_path,dir);
	strcat(data_path,name);

	// first send request with desired name
	int request_pipe_fd = open(request_path, O_WRONLY);
	if(request_pipe_fd<0){
		// perror("ERROR in pipe_client_init_channel opening request pipe:");
		// fprintf(stderr,"Server not running yet\n");
		return errno;
	}
	if(write(request_pipe_fd, name, namelen+1)!=(namelen+1)){
		perror("ERROR in pipe_client_init_channel writing to request pipe");
		return errno;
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
			return errno;
		}
	}

	// wait for new pipe to be created by the server
	// timeout after 5 tries
	int open_ctr=0;
	while(1){
		data_fd[ch] = open(data_path, O_RDONLY);
		if(data_fd[ch]>0) break;
		if(open_ctr>5){
			fprintf(stderr, "ERROR in pipe_client_init_channel timeout waiting for server\n");
			return -1;
		}
		open_ctr++;
		usleep(200000);
	};

	// all initialized now!
	running_flag[ch] = 1;

	// start helper thread if requested
	if(en_helper){
		// allocate memory for the read buffer
		buf[ch] = malloc(buf_len);
		buf_lens[ch] = buf_len;
		// start thread
		pthread_attr_t attr;
		pthread_attr_init(&attr);
		pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
		pthread_create(&read_listener_thread[ch], &attr, __read_listener_func, (void*)(long)ch);
		pthread_attr_destroy(&attr);
	}

	return 0;
}


int pipe_client_set_data_cb(int ch, void (*func)(int ch, char* data, int bytes))
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	data_cb_func[ch]=func;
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
	running_flag[ch]=0;
	data_cb_func[ch] = NULL;

	// if helper thread is running, quit it
	if(read_listener_thread[ch]){
		// send signal to thread, this is just to make the blocking read quit
		pthread_kill(read_listener_thread[ch], SIGUSR1);

#ifdef __ANDROID__
		errno = pthread_join(read_listener_thread[ch], NULL);
#else
		// do a timed join, 1 second timeout
		struct timespec thread_timeout;
		clock_gettime(CLOCK_REALTIME, &thread_timeout);
		thread_timeout.tv_sec += 1;
		errno = pthread_timedjoin_np(read_listener_thread[ch], NULL, &thread_timeout);
#endif
		if(errno==ETIMEDOUT){
			fprintf(stderr, "WARNING, %s timed out joining read thread\n", __FUNCTION__);
		}

		// free its read buffer
		free(buf[ch]);
		buf[ch] = NULL;
	}

	// clean everything up
	read_listener_thread[ch]=0;
	close(data_fd[ch]);
	data_fd[ch] = 0;
	close(control_fd[ch]);
	control_fd[ch] = 0;

	return;
}


void pipe_client_close_all(void)
{
	for(int i=0; i<N_CH; i++) pipe_client_close_channel(i);
	return;
}


