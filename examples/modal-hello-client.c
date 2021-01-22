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

#include <stdio.h>
#include <getopt.h>
#include <unistd.h>	// for usleep()
#include <string.h>

#include <modal_start_stop.h>
#include <modal_pipe_client.h>


// this is the directory used by the voxl-hello-server for named pipes
#define CHANNEL1_DIR	(MODAL_PIPE_DEFAULT_BASE_DIR "hello/")
#define CHANNEL2_DIR	(MODAL_PIPE_DEFAULT_BASE_DIR "hello2/")

// you may need a larger buffer for your application!
#define PIPE_READ_BUF_SIZE	1024
#define CLIENT_NAME	"modal-hello-client"

static int en_debug;
static int second_ch_en = 0;	// set with --second_channel argument



static void __print_usage(void)
{
	printf("\n\
By default this requests and opens a dedicated pipe from the\n\
server on the first channel located at /tmp/voxl-hello\n\
The new pipe will by default be called 'test' and therefore\n\
the server will create the new pipe: /tmp/voxl-hello/test\n\
\n\
If the hello-server was started with a second channel enabled,\n\
then you can instruct this client to read both channels with\n\
the --second_channel argument.\n\
The second channel lives at /tmp/voxl-hello2/\n\
\n\
-d, --debug                 print debug info\n\
-h, --help                  print this help message\n\
-s, --second_channel        enable second channel\n\
\n");
	return;
}


static void simple_cb(int ch, char* data, int bytes, __attribute__((unused)) void* context)
{
	// reading from a pipe will return 0 if the other end (server) closes
	// check for this (and negative  numbers indicating error) and quit.
	// your program doesn't need to quit, you can handle the server quitting
	// however you like to suite your needs. We just quit for this example.
	if(bytes<=0){
		fprintf(stderr, "Server Disconnected from channel %d\n", ch);
		fprintf(stderr, "quitting\n");
		main_running = 0;
		return;
	}

	// normal read with >0 bytes, print to the screen the result!
	printf("received %d bytes on channel %d: %s\n", bytes, ch, data);
	return;
}


static int parse_opts(int argc, char* argv[])
{
	static struct option long_options[] =
	{
		{"debug",			no_argument,		0,	'd'},
		{"help",			no_argument,		0,	'h'},
		{"second_channel",	no_argument,		0,	's'},
		{0, 0, 0, 0}
	};

	while(1){
		int option_index = 0;
		int c = getopt_long(argc, argv, "dhs", long_options, &option_index);

		if(c == -1) break; // Detect the end of the options.

		switch(c){
		case 0:
			// for long args without short equivalent that just set a flag
			// nothing left to do so just break.
			if (long_options[option_index].flag != 0) break;
			break;

		case 'd':
			en_debug = 1;
			break;

		case 'h':
			__print_usage();
			return -1;

		case 's':
			second_ch_en = 1;
			break;

		default:
			__print_usage();
			return -1;
		}
	}

	return 0;
}


int main(int argc, char* argv[])
{
	int ret;

	// check for options
	if(parse_opts(argc, argv)) return -1;

	// set some basic signal handling for safe shutdown.
	// quitting without cleanup up the pipe can result in the pipe staying
	// open and overflowing, so always cleanup properly!!!
	enable_signal_handler();
	main_running = 1;

	// request a new pipe from the server and assign callback
	int flags = EN_PIPE_CLIENT_SIMPLE_HELPER;
	if(en_debug) flags |= EN_PIPE_CLIENT_DEBUG_PRINTS;

	ret = pipe_client_init_channel(0, CHANNEL1_DIR, CLIENT_NAME, flags,\
														 PIPE_READ_BUF_SIZE);
	if(ret){
		fprintf(stderr, "ERROR opening primary channel:\n");
		pipe_client_print_error(ret);
		if(ret==PIPE_ERROR_SERVER_NOT_AVAILABLE){
			fprintf(stderr, "make sure to start modal-hello-server first!\n");
		}
		return -1;
	}
	pipe_client_set_simple_helper_cb(0, &simple_cb, NULL);

	// optionally start second channel
	if(second_ch_en){
		ret = pipe_client_init_channel(1, CHANNEL2_DIR, CLIENT_NAME,
							EN_PIPE_CLIENT_SIMPLE_HELPER, PIPE_READ_BUF_SIZE);
		if(ret){
			fprintf(stderr, "ERROR opening second channel:\n");
			pipe_client_print_error(ret);
			if(ret==PIPE_ERROR_SERVER_NOT_AVAILABLE){
				fprintf(stderr, "make sure to start modal-hello-server with the -s argument\n");
			}
			return -1;
		}
		pipe_client_set_simple_helper_cb(1, &simple_cb, NULL);
	}

	// send a hello message back to server for fun
	printf("sending hello to server control pipe\n");
	pipe_client_send_control_cmd(0, "hello from client!");
	if(second_ch_en) pipe_client_send_control_cmd(0, "hello from client!");

	char info_buffer[256];

	// keep going until signal handler sets the main_running flag to 0
	while(main_running){

		pipe_client_get_info_string(0, info_buffer, 256);

		printf("Server info sent: \"%s\"\n", info_buffer);

		usleep(500000);
	}

	// all done, signal pipe read threads to stop
	printf("attempting to close pipes\n");
	fflush(stdout);
	pipe_client_close_all();

	printf("exiting cleanly\n");
	return 0;
}