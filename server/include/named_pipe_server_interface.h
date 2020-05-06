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

#include <stdio.h>      // for fprintf
#include <unistd.h>     // for read() & write()
#include <errno.h>      // to check error in read() and write()
#include <fcntl.h>      // for O_WRONLY & O_RDONLY
#include <string.h>     // for strlen()
#include <sys/stat.h>   // for mkfifo()
#include <sys/types.h>  // for mkfifo()
#include <pthread.h>

// known data_pipe_paths for the request and control pipes
#define REQUEST_PATH NAMED_PIPE_DIR "request"
#define CONTROL_PATH NAMED_PIPE_DIR "control"


#define MAX_CLIENTS 16    // arbitrary sensible limit
static int num_open_data_pipes = 0;
static int data_pipe_fds[MAX_CLIENTS];
static char* data_pipe_paths[MAX_CLIENTS];
static int data_pipe_connected_flag[MAX_CLIENTS];

static pthread_t named_pipe_request_thread;
static int named_pipe_request_fd;
static pthread_t named_pipe_control_thread;
static int named_pipe_control_fd;
static int named_pipe_running_flag = 0;

// callback function pointer
static void (*control_callback_func)(char* string, int bytes)=NULL;

static void* named_pipe_request_listener(void* args);
static void* named_pipe_control_listener(void* args);
static int named_pipe_init();
static int named_pipe_create(char* name);



static int named_pipe_init()
{
    // make the directory for pipes to exist in
    if(mkdir(NAMED_PIPE_DIR, S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH)){
        if(errno!=EEXIST){
            perror("Error in named_pipe_init calling mkdir");
            return -1;
        }
    }

    // make the request pipe
    if(mkfifo(REQUEST_PATH, 0666)){
        if(errno!=EEXIST){
            perror("Error in named_pipe_init calling mkfifo");
            return -1;
        }
    }

    // make the request pipe
    if(mkfifo(CONTROL_PATH, 0666)){
        if(errno!=EEXIST){
            perror("Error in named_pipe_init calling mkfifo");
            return -1;
        }
    }

    named_pipe_running_flag = 1;
    pthread_attr_t tattr;
    pthread_attr_init(&tattr);
    pthread_create(&named_pipe_request_thread, &tattr, named_pipe_request_listener, NULL);
    pthread_create(&named_pipe_control_thread, &tattr, named_pipe_control_listener, NULL);

    return 0;
}


/**
 * @brief      create a new named pipe for sending data out
 *
 *             This is called by named_pipe_request_listener when a new request
 *             comes in
 *
 * @param      name  The name
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_create(char* name)
{
    // construct the string.
    char full_path[128];
    int len = sprintf(full_path, NAMED_PIPE_DIR "%s", name);
    if(len<0){
        perror("ERROR in named_pipe_create constructing path:");
        return -1;
    }
    len+=1; // add one to length to include the NULL character.

    // check if it was already open before making a new one
    for(int i=0; i<num_open_data_pipes; i++){
        if(strcmp(full_path,&data_pipe_paths[i][0])==0){
            fprintf(stderr,"named pipe %s already set up\n", full_path);
            return 0;
        }
    }

    // make the new pipe in the file system
    printf("making new fifo %s\n", full_path);
    if(mkfifo(full_path, 0666)){
        if(errno!=EEXIST){
            perror("ERROR in named_pipe_create calling mkfifo:");
            return -1;
        }
    }

    // open the pipe
    int fd = open(full_path, O_WRONLY);
    if(fd<0){
        perror("ERROR in named_pipe_create calling open:");
        return -1;
    }

    // save the path string to check against later
    data_pipe_paths[num_open_data_pipes] = malloc(len);
    if(data_pipe_paths[num_open_data_pipes]==NULL){
        perror("ERROR in named_pipe_create calling malloc:");
        return -1;
    }
    strcpy(data_pipe_paths[num_open_data_pipes],full_path);
    // save the file descriptor and bump the counter
    data_pipe_fds[num_open_data_pipes] = fd;
    num_open_data_pipes++;
    return 0;
}


static void* named_pipe_request_listener(__attribute__((unused)) void* args)
{
    char buf[128];

    int named_pipe_request_fd = open(REQUEST_PATH, O_RDONLY);
    if(named_pipe_request_fd<0){
        perror("ERROR in named_pipe_request_listener");
        return NULL;
    }

    while(named_pipe_running_flag){
        int bytes = read(named_pipe_request_fd, buf, sizeof(buf));
        if(bytes>0){
            named_pipe_create(buf);
        }
        else if(bytes==0){
            // return of 0 means nobody is on the other end of the pipe
            // just sleep waiting for a client to start
            usleep(500000);
        }
        else{
            // actual error occured
            if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
            fprintf(stderr, "request listener read returned %d, errno: %d\n", bytes, errno);
            usleep(500000); // must sleep or we go into loop when other end of the pipe is closed
        }
    }

    printf("named pipe request thread closing\n");
    return NULL;
}


static void* named_pipe_control_listener(__attribute__((unused)) void* args)
{
    char buf[128];

    int named_pipe_control_fd = open(CONTROL_PATH, O_RDONLY);
    if(named_pipe_control_fd<0){
        perror("ERROR in named_pipe_request_listener");
        return NULL;
    }

    while(named_pipe_running_flag){
        int bytes = read(named_pipe_control_fd, buf, sizeof(buf));
        if(bytes>0){
            if(control_callback_func){
                control_callback_func(buf, bytes);
            }
        }
        else if(bytes==0){
            // return of 0 means nobody is on the other end of the pipe
            // just sleep waiting for a client to start
            usleep(500000);
        }
        else{
            if(errno==EINTR) break; // caught the interrupt signal (ctrl-c), exit loop
            fprintf(stderr, "control listener read returned %d, errno: %d\n", bytes, errno);
            usleep(500000); // sleep and try again
        }
    }

    printf("named pipe control thread closing\n");
    return NULL;
}


static void named_pipe_set_control_callback(void (*func)(char* string, int bytes))
{
    control_callback_func=func;
}


/**
 * @brief      closes and deinitializes the data and control file descriptors.
 *
 *             The request file description was already closed after the request
 *             went through.
 */
static void named_pipe_close(void)
{
    // signal the request and control flags to stop
    named_pipe_running_flag = 0;
    // close the data pipes
    for(int i=0; i<num_open_data_pipes; i++){
        close(data_pipe_fds[i]);
        remove(data_pipe_paths[i]);
        free(data_pipe_paths[i]);
        data_pipe_connected_flag[i]=0;
    }
    num_open_data_pipes = 0;

    // close other two pipes
    close(named_pipe_request_fd);
    close(named_pipe_control_fd);
    remove(REQUEST_PATH);
    remove(CONTROL_PATH);

    return;
}


static int named_pipe_send_to_all(const char* data, int bytes)
{
    // go through all open data pipes. Also write to disconnected pipes, the
    // buffers won't fill up, write will just return 0. Keep track of success
    // and failures in the connected flag array.
    for(int i=0; i<num_open_data_pipes; i++){
        if(write(data_pipe_fds[i], data, bytes)==bytes){
            // write was successfull, mark connection as true
            data_pipe_connected_flag[i]=1;
        }
        else if(data_pipe_connected_flag[i]){
            // warn if write failed but was successful in the past
            fprintf(stderr,"WARNING client %d disconnected\n",i);
            data_pipe_connected_flag[i]=0;
        }
    }
    return 0;
}