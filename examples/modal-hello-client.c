/*******************************************************************************
 * Copyright 2022 ModalAI Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 ******************************************************************************/


#include <stdio.h>
#include <getopt.h>
#include <unistd.h>	// for usleep()
#include <string.h>

#include <modal_start_stop.h>
#include <modal_pipe_client.h>


// this is the directory used by the voxl-hello-server for named pipes
#define PIPE_NAME	"hello"

// you may need a larger buffer for your application!
#define PIPE_READ_BUF_SIZE	1024
#define CLIENT_NAME	"modal-hello-client"

static int en_debug;
static int en_auto_reconnect = 0;	// set with --auto-reconnect arg



static void _simple_cb(int ch, char* data, int bytes, __attribute__((unused)) void* context);

// second thread stuff
#include <stdlib.h>
int en_only_most_recent = 1;
pthread_t most_recent_callback_thread;
char* most_recent_buffer[2];
int most_recent_buffer_size[2];
int most_recent_buffer_bytes[2];
pthread_cond_t most_recent_cond = PTHREAD_COND_INITIALIZER;
pthread_mutex_t most_recent_mtx = PTHREAD_MUTEX_INITIALIZER;
int buf_with_most_recent_data = 0;
int buf_being_read = -1; // current index being read by user callback


// This is the callback that replaces the usual "simple" "camera" or "point cloud" helper
// and manages keeping buffers filled witht he most recent data and more importantly
// keeping the pipes flushed so they don't back up
static void _most_recent_mode_isr(int ch, char* data, int bytes, __attribute__((unused)) void* context)
{
	// first things first, lock the mutex
	pthread_mutex_lock(&most_recent_mtx);

	// fill buffer 0 unless it's currently being read. Try to stick to using
	// one buffer that may be able to stay in cache instead of needlessly
	// copying to two buffers back and forth when the other thread is backed up.
	int idx = buf_with_most_recent_data;
	if(idx == buf_being_read) idx = (idx+1)%2;

	printf("filling buf %d\n", idx);

	// see if the buffer is big enough. Go up by double so we aren't constantly
	// resizing this buffer if the packets grow a tiny bit
	if(most_recent_buffer_size[idx]<bytes){
		int new_size = bytes*2;
		most_recent_buffer[idx] = (char*)realloc(most_recent_buffer[idx], new_size);
		if(most_recent_buffer[idx]==NULL){
			perror("failed to realloc most recent buffer");
			pthread_mutex_unlock(&most_recent_mtx);
			return;
		}
		most_recent_buffer_size[idx] = new_size;
	}

	// copy data and flag that it is ready while inside the mutex lock
	memcpy(most_recent_buffer[idx], data, bytes);
	most_recent_buffer_bytes[idx] = bytes;
	buf_with_most_recent_data = idx;

	// finally signal the data is ready and unlock the mutex.
	// This process should have been quick and not held up the other thread
	// more importantly the other thread should not have held us up.
	// quickly go back to keeping the pipe flushed
	pthread_cond_signal(&most_recent_cond);
	pthread_mutex_unlock(&most_recent_mtx);

	return;
}


// This is the new second thread that waits for data to be ready and calls
// the user callback when data is ready. The user callback is expected to be
// slow and may block
static void* _most_recent_callback_thread_func(void* context)
{
	int ch = (long)context;

	printf("0\n");

	// TODO replace with c[ch].running when integrating to client.c
	//while(c[ch].running){
	while(main_running){

		// lock and wait for condition signal to say data is ready
		pthread_mutex_lock(&most_recent_mtx);
		pthread_cond_wait(&most_recent_cond, &most_recent_mtx);

		// record what index we are supposed to read, and sanity check the value
		int buf_in_use = buf_with_most_recent_data;
		if(buf_in_use<0 || buf_in_use>1){
			fprintf(stderr, "ERROR in %s, invalid buf_with_most_recent_data=%d\n",\
													__FUNCTION__, buf_in_use);
			pthread_mutex_unlock(&most_recent_mtx);
			continue;
		}

		// flag that we have started reading it while in the mutex, then unlock
		buf_being_read = buf_in_use;
		pthread_mutex_unlock(&most_recent_mtx);

		printf("reading buf %d\n", buf_being_read);

		// let the user do their thing
		// TODO read this funtion pointer and check it's not NULL when integrating
		_simple_cb(ch, most_recent_buffer[buf_in_use], \
								most_recent_buffer_bytes[buf_in_use], NULL);

		// now that we are done, flag that we are done with the buffer
		pthread_mutex_lock(&most_recent_mtx);
		buf_being_read = -1;
		pthread_mutex_unlock(&most_recent_mtx);
	}

	printf("Returning _most_recent_callback_thread\n");
	return NULL;
}


static int _setup_most_recent(int ch)
{
	if(en_debug) printf("spawning second helper thread\n");

	int ret = pipe_pthread_create(&most_recent_callback_thread,\
			_most_recent_callback_thread_func, (void*)(long)ch, THREAD_PRIORITY_RT_HIGH);
	//1 ms sleep to give the thread a chance to initialize before we return
	usleep(1000);
	return ret;
}








static void _print_usage(void)
{
	printf("\n\
This is a test of libmodal_pipe. It connects to the pipe dir /run/mpa/hello/\n\
created by modal-hello-server.\n\
\n\
Run this in debug mode to enable debug prints in the libmodal_pipe client code.\n\
You can also try the auto-reconnect mode which is useful for some projects but\n\
not all. This is a good example of using the simple helper feature.\n\
\n\
See the voxl-inspect-* examples in the voxl-mpa-tools repository for examples on\n\
reading other sorts of MPA data such as camera and IMU data\n\
\n\
-a, --auto-reconnect        enable auto-reconnect mode\n\
-d, --debug                 print debug info\n\
-h, --help                  print this help message\n\
\n");
	return;
}

// called whenever the simple helper has data for us to process
static void _simple_cb(int ch, char* data, int bytes, __attribute__((unused)) void* context)
{
	printf("received %d bytes on channel %d: %s\n", bytes, ch, data);
	printf("waiting\n");
	sleep(2);
	return;
}

// called whenever we connect or reconnect to the server
static void _connect_cb(int ch, __attribute__((unused)) void* context)
{
	int ret;
	fprintf(stderr, "channel %d connected to server\n", ch);

	// send a hello message back to server via the control pipe (for fun)
	// not all servers will have a control pie, it's optional
	printf("sending hello to server control pipe\n");
	ret = pipe_client_send_control_cmd(0, "hello from client!");
	if(ret<0){
		fprintf(stderr, "failed to send control command to server\n");
		pipe_print_error(ret);
	}

	// now we are connected and before we read data,
	// check that the type is correct!!!
	if(!pipe_is_type(PIPE_NAME, "text")){
		fprintf(stderr, "ERROR, pipe is not of type \"text\"\n");
		main_running = 0;
		return;
	}

	return;
}


// called whenever we disconnect from the server
static void _disconnect_cb(int ch, __attribute__((unused)) void* context)
{
	fprintf(stderr, "channel %d disconnected from server\n", ch);
	return;
}


// not many command line arguments
static int _parse_opts(int argc, char* argv[])
{
	static struct option long_options[] =
	{
		{"auto-reconnect",	no_argument,		0,	'a'},
		{"debug",			no_argument,		0,	'd'},
		{"help",			no_argument,		0,	'h'},
		{0, 0, 0, 0}
	};
	while(1){
		int option_index = 0;
		int c = getopt_long(argc, argv, "adh", long_options, &option_index);
		if(c == -1) break; // Detect the end of the options.
		switch(c){
		case 0:
			// for long args without short equivalent that just set a flag
			// nothing left to do so just break.
			if (long_options[option_index].flag != 0) break;
			break;
		case 'a':
			en_auto_reconnect = 1;
			break;
		case 'd':
			en_debug = 1;
			break;
		case 'h':
			_print_usage();
			return -1;
		default:
			_print_usage();
			return -1;
		}
	}
	return 0;
}


int main(int argc, char* argv[])
{
	int ret;

	// check for options
	if(_parse_opts(argc, argv)) return -1;

	// set some basic signal handling for safe shutdown.
	// quitting without cleanup up the pipe can result in the pipe staying
	// open and overflowing, so always cleanup properly!!!
	enable_signal_handler();
	main_running = 1;

	// for this test we will use the simple helper with optional debug mode
	int flags 						= CLIENT_FLAG_EN_SIMPLE_HELPER;
	if(en_debug)			flags  |= CLIENT_FLAG_EN_DEBUG_PRINTS;

	// enable auto reconnect flag if requested
	if(!en_auto_reconnect){
		flags  |= CLIENT_FLAG_DISABLE_AUTO_RECONNECT;
	}
	else{
		// in auto-reconnect mode, tell the user we are waiting
		printf("waiting for server\n");
	}

	// assign callabcks for data, connection, and disconnect. the "NULL" arg
	// here can be an optional void* context pointer passed back to the callbacks
	pipe_client_set_connect_cb(0, _connect_cb, NULL);
	pipe_client_set_disconnect_cb(0, _disconnect_cb, NULL);

	if(en_only_most_recent){
		pipe_client_set_simple_helper_cb(0, _most_recent_mode_isr, NULL);
		_setup_most_recent(0);
	}
	else{
		pipe_client_set_simple_helper_cb(0, _simple_cb, NULL);
	}

	// init connection to server. In auto-reconnect mode this will "succeed"
	// even if the server is offline, but it will connect later on automatically
	ret = pipe_client_open(0, PIPE_NAME, CLIENT_NAME, flags, PIPE_READ_BUF_SIZE);

	// check for success
	if(ret){
		fprintf(stderr, "ERROR opening channel:\n");
		pipe_print_error(ret);
		if(ret==PIPE_ERROR_SERVER_NOT_AVAILABLE){
			fprintf(stderr, "make sure to start modal-hello-server first!\n");
		}
		return -1;
	}

	// keep going until signal handler sets the main_running flag to 0
	while(main_running){
		usleep(500000);
	}

	// all done, signal pipe read threads to stop
	printf("closing\n");
	fflush(stdout);
	pipe_client_close_all();

	return 0;
}
