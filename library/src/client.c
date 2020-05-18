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


#include <stdio.h>	// for fprintf
#include <unistd.h>	// for read() & write()
#include <errno.h>	// to check error in read() and write()
#include <fcntl.h>	// for O_WRONLY & O_RDONLY
#include <string.h>	// for strlen()
#include <stdlib.h>	// for malloc
#include <pthread.h>

#include <voxl_pipe_client.h>

#define MAX_CH	16	// arbitrary sensible limit

static int running_flag[MAX_CH];	// each index set to 1 once a channel is running
static int data_fd[MAX_CH];	// this is the file descriptor to read data from
static int control_fd[MAX_CH];		// one control pipe per channel, store fd here

static void (*data_cb_func[MAX_CH])(int ch, char* data, int bytes);

static void*		__read_listener_func(void* context);
static pthread_t	read_listener_thread[MAX_CH];	// one request pthread per channel

typedef struct read_thread_context_t{
	int ch;
	int buf_len;
} read_thread_context_t;


static void* __read_listener_func(void* context)
{
	read_thread_context_t* c = (read_thread_context_t*)context;
	int ch = c->ch;
	int buf_len = c->buf_len;
	char buf[buf_len];

	while(running_flag[ch]){
		int bytes = read(data_fd[ch], buf, buf_len);
		if(bytes<=0){
			if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
			fprintf(stderr, "read returned %d, errno: %d, server likely disconnected\n", bytes, errno);
			usleep(500000); // sleep and try again
		}
		else if(data_cb_func[ch]) data_cb_func[ch](ch,buf,bytes);
	}
	return NULL;
}



int pipe_client_init_channel(int ch, char* dir, char* name, int en_helper, int buf_len)
{
	// sanity checks
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in pipe_client_init_channel, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	if(running_flag[ch]){
		fprintf(stderr, "ERROR in pipe_client_init_channel, channel %d already running\n", ch);
		return -1;
	}
	if(buf_len<1){
		fprintf(stderr, "ERROR in pipe_client_init_channel, buffer length should be >0\n");
		return -1;
	}

	// validity checking
	int dirlen = strlen(dir);
	if(dirlen<1){
		fprintf(stderr, "ERROR in pipe_client_init_channel, empty directory string provided\n");
		return -1;
	}
	if(dir[dirlen-1]!='/'){
		fprintf(stderr, "ERROR in pipe_client_init_channel, directory string should end in '/'\n");
		return -1;
	}
	int namelen = strlen(name);
	if(namelen<1){
		fprintf(stderr, "ERROR in pipe_client_init_channel, empty name string provided\n");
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
		perror("ERROR in pipe_client_init_channel opening request pipe:");
		fprintf(stderr,"Server not running yet\n");
		return -1;
	}
	if(write(request_pipe_fd, name, namelen+1)!=(namelen+1)){
		perror("ERROR in pipe_client_init_channel writing to request pipe");
		return -1;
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
			return -1;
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

	// start the read thread if enabled
	if(en_helper){
		read_thread_context_t* context = malloc(sizeof(read_thread_context_t));
		context->ch = ch;
		context->buf_len = buf_len;
		pthread_attr_t tattr;
		pthread_attr_init(&tattr);
		pthread_create(&read_listener_thread[ch], &tattr, __read_listener_func, context);
	}
	return 0;
}


int pipe_client_set_data_cb(int ch, void (*func)(int ch, char* data, int bytes))
{
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in pipe_client_set_data_cb, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	data_cb_func[ch]=func;
	return 0;
}


int pipe_client_get_fd(int ch)
{
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in pipe_client_get_fd, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	if(data_fd[ch]<=0){
		fprintf(stderr, "ERROR in pipe_client_get_fd, channel not initialized yet\n");
		return -1;
	}
	return data_fd[ch];
}


int pipe_client_send_control_cmd(int ch, char* cmd)
{
	if(control_fd[ch]==0){
		fprintf(stderr, "ERROR in pipe_client_send_control_cmd, not initialized yet\n");
		return -1;
	}
	int len = strlen(cmd)+1;
	if(write(control_fd[ch], cmd, len)!=len){
		perror("ERROR in pipe_send_ctrl_cmd:");
		return -1;
	}
	return 0;
}


void pipe_client_close_channel(int ch)
{
	// nothing to do if not running
	if(!running_flag[ch]) return;
	running_flag[ch]=0;
	close(data_fd[ch]);
	close(control_fd[ch]);
	data_fd[ch] = 0;
	control_fd[ch] = 0;
	data_cb_func[ch] = NULL;

	// TODO: pthread join can potentially lock
	// maybe do a timed join on the read thread?
	return;
}


void pipe_client_close_all(void)
{
	for(int i=0; i<MAX_CH; i++) pipe_client_close_channel(i);
	return;
}


