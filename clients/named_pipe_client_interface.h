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

/**
 * insert long-winded user manual here
 */

#ifndef NAMED_PIPE_DIR
#error "you must define NAMED_PIPE_DIR before including named_pipe_client_interface.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>  // for fprintf
#include <unistd.h> // for read() & write()
#include <errno.h>  // to check error in read() and write()
#include <fcntl.h>  // for O_WRONLY & O_RDONLY
#include <string.h> // for strlen()

// known paths for the request and control pipes
#define REQUEST_PATH NAMED_PIPE_DIR "request"
#define CONTROL_PATH NAMED_PIPE_DIR "control"

// save file descriptors for data and control pipes once opened.
static int data_pipe_fd = 0;
static int control_pipe_fd = 0;

// Declare all functions available in this header. Definitions & docs below.
static int named_pipe_init(char* name);
static int named_pipe_send_control_cmd(char* control_cmd);
static void named_pipe_close(void);


/**
 * @brief      Initialized a new dedicated pipe from the server for this app.
 *
 *             First, this sends the client-specific "name" string to the
 *             server's request pipe at NAMED_PIPE_DIR/request. The server will
 *             respond by opening a new dedicated pipe for this client at the
 *             location NAMED_PIPE_DIR/name
 *
 *             This function waits up to a second for the server to make this
 *             pipe. It is then opened with the O_RDONLY for blocking reads and
 *             its file descripter is saved in the data_pipe_fd variable for the
 *             client to read.
 *
 *             Additionaly, this opens the NAMED_PIPE_DIR/control pipe with the
 *             O_WRONLY flag. Its file desriptor is saved to the control_pipe_fd
 *             variable for the user to send control commands to the server. The
 *             client can use the named_pipe_send_control() function as a helper
 *             to do this.
 *
 * @param      name  desired name of the dedicated pipe to be created
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_init(char* name)
{
    // first send request with desired name
    int request_pipe_fd = open(REQUEST_PATH, O_WRONLY);
    if(request_pipe_fd<0){
        perror("client request pipe open error");
        fprintf(stderr,"Server not running yet\n");
        return -1;
    }
    int req_len = strlen(name)+1;
    if(write(request_pipe_fd, name, req_len)!=req_len){
        perror("client error writing to request fifo");
        return -1;
    }
    close(request_pipe_fd);

    // open the control pipe while we wait for server to service the request
    control_pipe_fd = open(CONTROL_PATH, O_WRONLY);
    if(control_pipe_fd<0){
        perror("client error opening control pipe");
        return -1;
    }

    // construct the final data path we want to open
    char buf[128];
    sprintf(buf, NAMED_PIPE_DIR "%s", name);

    // wait for new pipe to be created by the server
    // timeout after 5 tries
    int open_ctr=0;
    while(open_ctr<5){
        data_pipe_fd = open(buf, O_RDONLY);
        if(data_pipe_fd>0){
            printf("client opened %s successfully\n", buf);
            return 0;
        }
        open_ctr++;
        usleep(200000);
    }
    fprintf(stderr, "timeout waiting for server\n");
    return -1;
}


/**
 * @brief      send a control command string to the server
 *
 *             Available valid strings are server-dependent. For example the
 *             "zero" string can be sent to voxl-hello-server to zero-out the
 *             current calibration. This file is intended to be a generic
 *             interface for clients to use to talk to a named-pipe interface so
 *             we don't pre-define strings here.
 *
 * @param      control_string  The control string
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_send_control_cmd(char* control_cmd)
{
    if(control_pipe_fd==0){
        fprintf(stderr, "ERROR in named_pipe_send_control, not initialized yet\n");
    }
    int len = strlen(control_cmd)+1;
    if(write(control_pipe_fd, control_cmd, len)!=len){
        perror("ERROR in named_pipe_send_ctrl_cmd");
        return -1;
    }
    return 0;
}


/**
 * @brief      closes and deinitializes the data and control file descriptors.
 *
 *             The request file description was already closed after the request
 *             went through.
 */
static void named_pipe_close(void)
{
    close(data_pipe_fd);
    close(control_pipe_fd);
    data_pipe_fd = 0;
    control_pipe_fd = 0;
    return;
}


#ifdef __cplusplus
}
#endif