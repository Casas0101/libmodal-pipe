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



static void _print_usage(void)
{
	printf("\n\
By default this requests and opens a dedicated pipe from the\n\
server on the first channel located at /run/mpa/hello/\n\
\n\
If the hello-server was started with the second channel flag enabled,\n\
it will read from /run/mpa/voxl-hello2/ instead.\n\
\n\
-d, --debug                 print debug info\n\
-h, --help                  print this help message\n\
-s, --second_channel        enable second channel\n\
\n");
	return;
}


static void _simple_cb(int ch, char* data, int bytes, __attribute__((unused)) void* context)
{
	// normal read with >0 bytes, print to the screen the result!
	printf("received %d bytes on channel %d: %s\n", bytes, ch, data);
	return;
}

static void _disconnect_cb(int ch, __attribute__((unused)) void* context)
{
	fprintf(stderr, "Server Disconnected from channel %d\n", ch);
	main_running = 0;
	return;
}


static int _parse_opts(int argc, char* argv[])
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
			_print_usage();
			return -1;

		case 's':
			second_ch_en = 1;
			break;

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

	// choose which pipe to connect to
	char* pipe_dir;
	if(second_ch_en)	pipe_dir = CHANNEL2_DIR;
	else				pipe_dir = CHANNEL1_DIR;

	// for this test we will use the simple helper with optional debug mode
	int flags = EN_PIPE_CLIENT_SIMPLE_HELPER;
	if(en_debug) flags |= EN_PIPE_CLIENT_DEBUG_PRINTS;

	// init connection to server
	ret = pipe_client_init_channel(0, pipe_dir, CLIENT_NAME, flags, PIPE_READ_BUF_SIZE);

	// check for success
	if(ret){
		fprintf(stderr, "ERROR opening channel:\n");
		pipe_client_print_error(ret);
		if(ret==PIPE_ERROR_SERVER_NOT_AVAILABLE){
			fprintf(stderr, "make sure to start modal-hello-server first!\n");
		}
		return -1;
	}

	// assign simple helper data a disconnect callbacks
	pipe_client_set_simple_helper_cb(0, _simple_cb, NULL);
	pipe_client_set_disconnect_cb(0, _disconnect_cb, NULL);

	// send a hello message back to server (for fun)
	printf("sending hello to server control pipe\n");
	pipe_client_send_control_cmd(0, "hello from client!");

	// read info pipe from server (for fun)
	char info_buffer[256];
	if(pipe_client_get_info_string(0, info_buffer, 256)<0){
		fprintf(stderr, "failed to read info from server\n");
	}
	else{
		printf("Server gave info: \"%s\"\n", info_buffer);
	}

	// keep going until signal handler sets the main_running flag to 0
	while(main_running){
		usleep(500000);
	}

	// all done, signal pipe read threads to stop
	printf("attempting to close pipes\n");
	fflush(stdout);
	pipe_client_close_all();

	printf("exiting cleanly\n");
	return 0;
}