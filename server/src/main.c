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
#include <unistd.h>
#include <math.h>
#include <pthread.h>
#include <getopt.h>
#include <signal.h>
#include <unistd.h>
#include <stdlib.h>

// ModalAI libs, uncomment if required
// #include <voxl_io.h>
// #include <rc_math.h>

// local includes
#include "named_pipe_server_interface.h"

#include "config_file.h"
#include "start_stop.h"

// this is the directory used by the voxl-hello-server for named pipes
#define NAMED_PIPE_DIR			"/tmp/voxl-hello/"
#define SECOND_NAMED_PIPE_DIR	"/tmp/voxl-hello2/"

// local vars
static int debug_en;
static int second_ch_en;


// printed if some invalid argument was given
static void __print_usage(void)
{
	printf("\n\
voxl-hello-server usually runs as a systemd background service. However, for debug\n\
purposes it can be started from the command line manually with any of the following\n\
debug options. When started from the command line, voxl-hello-server will automatically\n\
stop the background service so you don't have to stop it manually\n\
\n\
-d, --debug                 print debug info\n\
-h, --help                  print this help message\n\
-s, --second_channel        enable second channel\n\
\n");
	return;
}

static void __control_pipe_handler(int ch, char* string, int bytes)
{
	printf("Server received new command through the control pipe!\n");
	printf("channel: %d bytes: %d string: %s\n", ch, bytes, string);
	return;
}

static void __request_pipe_handler(int ch, char* string, __attribute__((unused)) int bytes)
{
	printf("Server received request for new pipe from a client!\n");
	printf("channel: %d client name: %s\n", ch, string);
	return;
}

static int __parse_opts(int argc, char* argv[])
{
	static struct option long_options[] =
	{
		{"debug",				no_argument,	0,	'd'},
		{"help",				no_argument,	0,	'h'},
		{"second_channel",		no_argument,	0,	's'},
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
			debug_en = 1;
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
	// check for options, some options may not require proceeding beyond this point
	if(__parse_opts(argc, argv)) return -1;

	printf("loading config file\n");
	if(config_file_load()) return -1;
	config_file_print();


////////////////////////////////////////////////////////////////////////////////
// gracefully handle an existing instance of the process and associated PID file
////////////////////////////////////////////////////////////////////////////////

	// make sure another instance isn't running
	// if return value is -3 then a background process is running with
	// higher privaledges and we couldn't kill it, in which case we should
	// not continue or there may be hardware conflicts. If it returned -4
	// then there was an invalid argument that needs to be fixed.
	if(kill_existing_process(2.0)<-2) return -1;

	// start signal handler so we can exit cleanly
	if(enable_signal_handler()==-1){
		fprintf(stderr,"ERROR: failed to start signal handler\n");
		return -1;
	}


////////////////////////////////////////////////////////////////////////////////
// do any setup and start threads HERE
////////////////////////////////////////////////////////////////////////////////

	// start first channel
	if(named_pipe_init_channel(0, NAMED_PIPE_DIR)) return -1;
	named_pipe_set_control_cb(0, __control_pipe_handler);
	named_pipe_set_request_cb(0, __request_pipe_handler);

	// start second channel if enabled
	if(second_ch_en){
		if(named_pipe_init_channel(1, SECOND_NAMED_PIPE_DIR)) return -1;
		named_pipe_set_control_cb(1, __control_pipe_handler);
		named_pipe_set_request_cb(1, __request_pipe_handler);
	}

	// make PID file to indicate your project is running
	// due to the check made on the call to rc_kill_existing_process() above
	// we can be fairly confident there is no PID file already and we can
	// make our own safely.
	make_pid_file();

////////////////////////////////////////////////////////////////////////////////
// all threads started, wait for signal handler to stop it
////////////////////////////////////////////////////////////////////////////////

	main_running=1; // this is an extern variable in start_stop.c
	char str[]="hello";

	printf("Init complete, entering main loop\n");
	while(main_running){

		// send to first channel
		if(debug_en) printf("sending \"%s\" to channel 0\n", str);
		named_pipe_send_to_channel(0, str, sizeof(str));

		// optionally send to second channel
		if(second_ch_en){
			if(debug_en) printf("sending \"%s\" to channel 1\n", str);
			named_pipe_send_to_channel(1, str, sizeof(str));
		}

		// run about 1hz
		usleep(1000000);
	}

////////////////////////////////////////////////////////////////////////////////
// Stop all the threads and do cleanup HERE
////////////////////////////////////////////////////////////////////////////////

	printf("Starting shutdown sequence\n");
	named_pipe_close_all_channels();
	remove_pid_file();
	printf("EXITING\n");
	return 0;
}
