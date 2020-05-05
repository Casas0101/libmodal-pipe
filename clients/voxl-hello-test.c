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


// This is the name of the dedicated pipe that the server will create for this app
// the name of the app itself is a good choice
#define MY_DEDICATED_PIPE_NAME "voxl-hello-test"
// this is the directory used by the voxl-hello-server for named pipes
#define NAMED_PIPE_DIR "/tmp/voxl-hello/"
#include "named_pipe_client_interface.h"

// global running flag, set to 0 by signal handler to trigger shutdown
int running = 1;


static void sigint_cb(int sig){
    fprintf(stderr, "client received sigint %d\n", sig);
    running = 0;
    return;
}


int main()
{
    // set some basic signal handling for safe shutdown. It critical that we use
    // sigaction() instead of signal() so blocking reads of the named pipe are
    // released when an interrupt signal is received.
    struct sigaction sigint_action = {.sa_handler=sigint_cb};
    sigaction(SIGINT, &sigint_action, 0);

    // talk to the server to ask for a new pipe
    if(named_pipe_init(MY_DEDICATED_PIPE_NAME)) return -1;

    // keep going until running becomes 0. This is a basic loop for reading a
    // blocking pipe with a check for interrupt exit signal
    while(running){
        char buf[32];
        int bytes = read(data_pipe_fd, buf, sizeof(buf));
        if(bytes<=0){
            if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
            fprintf(stderr, "read returned %d, errno: %d, server likely disconnected\n", bytes, errno);
            usleep(500000); // sleep and try again
        }
        else{
            // DO YOUR DATA HANDLING HERE
            printf("client read %d bytes, val: %s\n", bytes, buf);
        }
    }

    printf("client closing and exiting\n");
    named_pipe_close();

    return 0;
}