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
#include <sys/stat.h>	// for mkfifo
#include <sys/types.h>	// for mkfifo
#include <signal.h>		// for pthread_kill
#include <pthread.h>

#include <modal_pipe_sink.h>
#include "misc.h"


// shorten the name of PIPE_SINK_MAX_CHANNELS to improve code readability
#define N_CH		PIPE_SINK_MAX_CHANNELS

static int running_flag[N_CH];	// each index set to 1 once a channel is running
static int pipe_fd[N_CH];			// this is the file descriptor to read data from
static char* paths[N_CH];			// paths of pipes so we can remove later
static char* buf[N_CH];			// read buffers on heap
static int buf_lens[N_CH];		// length of read buffers

// user callback functions
static sink_simple_cb* simple_cb_func[N_CH];
static void* simple_cb_context[N_CH];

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

	// wait until running is set to 0. the read will return when it gets a signal
	while(running_flag[ch]){
		bytes_read = read(pipe_fd[ch], buf[ch], buf_lens[ch]);
		if(simple_cb_func[ch]) simple_cb_func[ch](ch, buf[ch], bytes_read, simple_cb_context[ch]);
	}

	// printf("sink channel %d helper thread exiting cleanly\n", ch);
	return NULL;
}


int pipe_sink_init_channel(int ch, char* path, int flags, int buf_len)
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
	if((flags & EN_PIPE_SINK_SIMPLE_HELPER) && buf_len<1){
		fprintf(stderr, "ERROR in %s, buffer length should be >0 when enabling simple helper\n", __FUNCTION__);
		return -1;
	}

	// validity checking
	int pathlen = strlen(path);
	if(pathlen<1){
		fprintf(stderr, "ERROR in %s, empty path string provided\n", __FUNCTION__);
		return -1;
	}
	if(path[pathlen-1]=='/'){
		fprintf(stderr, "ERROR in %s, path string can't end in '/'\n", __FUNCTION__);
		return -1;
	}

	// make any necessary parent directories
	if(_mkdir(path)){
		fprintf(stderr, "Error in %s making directory\n", __FUNCTION__);
		return -1;
	}

	// make the new pipe
	if(mkfifo(path, 0666)){
		if(errno!=EEXIST){
			perror("failed to mkfifo");
			return -1;
		}
	}

	// now open the new path
	int fd = open(path, O_RDWR);
	if(fd<0){
		perror("ERROR in pipe_sink_init_channel opening pipe");
		return -1;
	}

	// save information for later
	pipe_fd[ch] = fd;
	paths[ch]=malloc(pathlen+1);
	strcpy(paths[ch],path);

	// all initialized now!
	running_flag[ch] = 1;

	// start helper thread if requested
	if(flags & EN_PIPE_SINK_SIMPLE_HELPER){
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


int pipe_sink_set_simple_cb(int ch, sink_simple_cb* cb, void* context)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	simple_cb_context[ch] = context;
	simple_cb_func[ch] = cb;
	return 0;
}


int pipe_sink_get_fd(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return -1;
	}
	if(pipe_fd[ch]<=0){
		fprintf(stderr, "ERROR in %s, channel not initialized yet\n", __FUNCTION__);
		return -1;
	}
	return pipe_fd[ch];
}


void pipe_sink_close_channel(int ch)
{
	if(ch<0 || ch>=N_CH){
		fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, N_CH-1);
		return;
	}

	// nothing to do if not running
	if(!running_flag[ch]) return;

	// signal to stop running and disable callback
	running_flag[ch] = 0;
	simple_cb_func[ch] = NULL;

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
	close(pipe_fd[ch]);
	pipe_fd[ch] = 0;
	remove(paths[ch]);
	free(paths[ch]);
	paths[ch] = NULL;

	return;
}


void pipe_sink_close_all(void)
{
	for(int i=0; i<N_CH; i++) pipe_sink_close_channel(i);
	return;
}


