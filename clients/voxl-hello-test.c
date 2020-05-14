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


// not much to include, named_pipe_client_interface.h has all of the includes
// necessary for opening and reading the named pipe
#include <stdio.h>
#include <signal.h>
#include <getopt.h>

#include "pipe_client_interface.h"


// this is the directory used by the voxl-hello-server for named pipes
#define CHANNEL1_DIR		"/tmp/voxl-hello/"
#define CHANNEL2_DIR	"/tmp/voxl-hello2/"

// you may need a larger buffer for your application!
#define PIPE_READ_BUF_SIZE	1024

static int running = 1;			// set to 0 by signal handler to trigger shutdown
static int second_ch_en = 0;	// set with --second_channel argument
static char name[128] = "test";	// Change with --name argument


static void __print_usage(void)
{
	printf("\n\
By default this requests and opens a dedicated pipe from the\n\
server on the first channel located at /tmp/voxl-hello\n\
The new pipe will by default be called 'test' and therefore\n\
the server will create the new pipe: /tmp/voxl-hello/test\n\
\n\
To test multiple clients at once, they must all have unique\n\
names. You can change the pipe name from default with the\n\
--name argument.\n\
\n\
If the hello-server was started with a second channel enabled,\n\
then you can instruct this client to read both channels with\n\
the --second_channel argument.\n\
The second channel lives at /tmp/voxl-hello2/\n\
\n\
-h, --help                  print this help message\n\
-n, --name {name}           set the client name\n\
-s, --second_channel        enable second channel\n\
\n");
	return;
}


static void sigint_cb(int sig){
	fprintf(stderr, "client received sigint %d\n", sig);
	running = 0;
	return;
}


static void data_cb(int ch, char* data, int bytes){
	fprintf(stderr, "received %d bytes on channel %d: %s\n", ch, bytes, data);
	return;
}


static int parse_opts(int argc, char* argv[])
{
	static struct option long_options[] =
	{
		{"help",			no_argument,		0,	'h'},
		{"name",			required_argument,	0,	'n'},
		{"second_channel",	no_argument,		0,	's'},
		{0, 0, 0, 0}
	};

	while(1){
		int option_index = 0;
		int c = getopt_long(argc, argv, "hns", long_options, &option_index);

		if(c == -1) break; // Detect the end of the options.

		switch(c){
		case 0:
			// for long args without short equivalent that just set a flag
			// nothing left to do so just break.
			if (long_options[option_index].flag != 0) break;
			break;

		case 'h':
			__print_usage();
			return -1;

		case 'n':
			printf("using name: %s\n", optarg);
			strcpy(name,optarg);
			break;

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
	// check for options
	if(parse_opts(argc, argv)) return -1;

	// set some basic signal handling for safe shutdown. It's critical to use
	// sigaction() instead of signal() so blocking reads of the named pipe are
	// released when an interrupt signal is received.
	struct sigaction sigint_action = {.sa_handler=sigint_cb};
	sigaction(SIGINT, &sigint_action, 0);

	// request a new pipe from the server and assign callback
	if(pipe_client_init_channel(0, CHANNEL1_DIR, name, PIPE_READ_BUF_SIZE)) return -1;
	pipe_client_set_data_cb(0, data_cb);

	// optionally start second channel
	if(second_ch_en){
		if(pipe_client_init_channel(1, CHANNEL2_DIR, name, PIPE_READ_BUF_SIZE)) return -1;
		pipe_client_set_data_cb(1, data_cb);
	}

	// send a hello message back to server for fun
	pipe_client_send_control_cmd(0, "hello from client!");
	if(second_ch_en) pipe_client_send_control_cmd(0, "hello from client!");

	// keep going until signal handler sets the running flag to 0
	while(running) usleep(500000);

	// all done, signal pipe read threads to stop
	printf("client closing and exiting\n");
	pipe_client_close_all();

	return 0;
}