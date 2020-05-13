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


#ifdef __cplusplus
extern "C" {
#endif


////////////////////////////////////////////////////////////////////////////////
// function declarations for the user
////////////////////////////////////////////////////////////////////////////////

/**
 * @brief      Initialize an set up a single channel
 *
 *             This will create the user-specified directory and within it
 *             create a request pipe and control pipe for the server to read
 *             from. This also starts two lightweight pthreads to service the
 *             request and control pipes.
 *
 * @param[in]  ch    channel to init
 * @param[in]  dir   The directory to create to house the pipes
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_init_channel(int ch, char* dir);


/**
 * @brief      create a new named pipe for sending data out
 *
 *             This is called by __request_listener_func when a new request
 *             comes in so the server doesn't have to do this themselves. This
 *             function is make available if the server needs to create a
 *             default data pipe that is open without the need for a client
 *             requesting it.
 *
 * @param[in]  ch    channel to put make the pipe in
 * @param      name  The name of the pipe
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_create(int ch, char* name);


/**
 * @brief      assign a callback function to be called when a message is
 *             received on a control pipe
 *
 *             The user-defined callback should return void and take 3 arguments
 *
 *             - the channel the control message was received on. Although
 *               callback functions can be assigned individually for each
 *               channel, this allows a single callback to be assigned for all
 *               channels and still be able to differentiate which channel the
 *               message was received on.
 *
 *             - string as read from the control pipe
 *
 *             - number of bytes read fom the control pipe
 *
 * @param[in]  ch    channel to assign the callback to
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_set_control_cb(int ch, void (*func)(int ch, char* string, int bytes));


/**
 * @brief      assign a callback function to be called when a message is
 *             received on a request pipe and a new data pipe has been created
 *
 *             This is entirely optional since a new data pipe will be created
 *             automatically before this callback is executed. This exists so
 *             that the server can be aware when new clients connect and
 *             initialize hardware as necessary.
 *
 *             The user-defined callback should return void and take 3 arguments
 *
 *             - The channel the request message was received on. Although
 *               callback functions can be assigned individually for each
 *               channel, this allows a single callback to be assigned for all
 *               channels and still be able to differentiate which channel the
 *               message was received on.
 *
 *             - string as read from the request pipe, typically the name of the
 *               client
 *
 *             - number of bytes read from the request pipe
 *
 * @param[in]  ch    channel to assign the callback to
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_set_request_cb(int ch, void (*func)(int ch, char* string, int bytes));


/**
 * @brief      send data to all clients in one channel
 *
 * @param[in]  ch     channel to send to
 * @param[in]  data   pointer to data to send
 * @param[in]  bytes  number of byes to send
 *
 * @return     0 on success, -1 on failure
 */
static int named_pipe_send_to_channel(int ch, char* data, int bytes);


/**
 * @brief      closes and deinitializes a single channel
 *
 *             This removes the named pipes from the file system so clients are
 *             informed the server has closed. If a client want to reconnect to
 *             the server after this they must send a new request.
 *
 * @param[in]  ch    channel to close
 */
static void named_pipe_close(int ch);


/**
 * @brief      closes and deinitializes all channels
 *
 *             This removes the named pipes from the file system so clients are
 *             informed the server has closed. If a client want to reconnect to
 *             the server after this they must send a new request.
 */
static void named_pipe_close_all_channels();


////////////////////////////////////////////////////////////////////////////////
// now actual code
////////////////////////////////////////////////////////////////////////////////

#include <stdio.h>		// for fprintf
#include <unistd.h>		// for read() & write()
#include <errno.h>		// to check error in read() and write()
#include <fcntl.h>		// for O_WRONLY & O_RDONLY
#include <string.h>		// for strlen()
#include <sys/stat.h>	// for mkfifo()
#include <sys/types.h>	// for mkfifo()
#include <pthread.h>


#define MAX_CLIENT	16	// arbitrary sensible limit
#define MAX_CH		16	// arbitrary sensible limit

static int			running_flag[MAX_CH];		// each index set to 1 once a channel is running
static char*		channel_base_dir[MAX_CH];	// string containing base directory for each channel
static char*		request_path[MAX_CH];		// string containing request pipe path for each channel
static char*		control_path[MAX_CH];		// string containing control pipe path for each channel
static pthread_t	request_thread[MAX_CH];		// one request pthread per channel
static pthread_t	control_thread[MAX_CH];		// one control pthread per channel
static int			request_fd[MAX_CH];			// one request pipe per channel, store fd here
static int			control_fd[MAX_CH];			// one control pipe per channel, store fd here
static int			n_data_pipes[MAX_CH];		// counter of data pipes in each channel
static int			data_fd[MAX_CH][MAX_CLIENT];// 2D array of all file descriptors for data pipes
static char*		data_path[MAX_CH][MAX_CLIENT];// store path of each data pipe to check for duplicates
static int			client_connected[MAX_CH][MAX_CLIENT]; // keep track as clients connect and disconnect

// callback function pointerss
static void (*control_cb_func[MAX_CH])(int ch, char* string, int bytes);
static void (*request_cb_func[MAX_CH])(int ch, char* string, int bytes);

// local thread function declarations
static void* __request_listener_func(void* args);
static void* __control_listener_func(void* args);


static int named_pipe_init_channel(int ch, char* dir)
{
	// sanity checks
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in named_pipe_init_channel, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	if(running_flag[ch]){
		fprintf(stderr, "ERROR in named_pipe_init_channel, channel %d already running\n", ch);
		return -1;
	}

	// validity checking
	int dirlen = strlen(dir);
	if(dirlen<1){
		fprintf(stderr, "ERROR in named_pipe_init_channel, empty directory string provided\n");
		return -1;
	}
	if(dir[dirlen-1]!='/'){
		fprintf(stderr, "ERROR in named_pipe_init_channel, directory string should end in '/'\n");
		return -1;
	}
	for(int i=0; i<MAX_CH; i++){
		if(strcmp(dir,channel_base_dir[i])==0){
			fprintf(stderr,"ERROR in named_pipe_init_channel %s already in use\n", dir);
			return -1;
		}
	}

	// duplicate the directory into local mem to save for later
	// also make request and control paths
	channel_base_dir[ch]=malloc(dirlen+1);
	strcpy(channel_base_dir[ch],dir);
	request_path[ch]=malloc(dirlen+1+7);
	strcpy(request_path[ch],dir);
	strcat(request_path[ch],"request");
	control_path[ch]=malloc(dirlen+1+7);
	strcpy(control_path[ch],dir);
	strcat(control_path[ch],"control");

	// make the directory for pipes to exist in
	if(mkdir(channel_base_dir[ch], S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH)){
		if(errno!=EEXIST){
			perror("Error in named_pipe_init_channel calling mkdir");
			return -1;
		}
	}

	// make the request pipe
	if(mkfifo(request_path[ch], 0666)){
		if(errno!=EEXIST){
			perror("Error in named_pipe_init_channel calling mkfifo");
			return -1;
		}
	}
	request_fd[ch] = open(request_path[ch], O_RDONLY);
	if(request_fd[ch]<0){
		perror("Error in named_pipe_init_channel opening request path");
		return -1;
	}

	// make the control pipe
	if(mkfifo(control_path[ch], 0666)){
		if(errno!=EEXIST){
			perror("Error in named_pipe_init_channel calling mkfifo");
			return -1;
		}
	}
	control_fd[ch] = open(control_path[ch], O_RDONLY);
	if(control_fd[ch]<0){
		perror("Error in named_pipe_init_channel opening control path");
		return -1;
	}

	running_flag[ch] = 1;
	pthread_attr_t tattr;
	pthread_attr_init(&tattr);
	pthread_create(&request_thread[ch], &tattr, __request_listener_func, (void*)ch);
	pthread_create(&control_thread[ch], &tattr, __control_listener_func, (void*)ch);

	return 0;
}


static int named_pipe_create(int ch, char* name)
{
	// sanity checks
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in named_pipe_create, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	if(!running_flag[ch]){
		fprintf(stderr, "ERROR in named_pipe_create, channel %d not initialized yet\n", ch);
		return -1;
	}

	// construct the string.
	char full_path[128];
	int len = sprintf(full_path, "%s%s", channel_base_dir[ch], name);
	if(len<0){
		perror("ERROR in named_pipe_create constructing path:");
		return -1;
	}
	len+=1; // add one to length to include the NULL character.

	// check if it was already open before making a new one
	for(int i=0; i<n_data_pipes[ch]; i++){
		if(strcmp(full_path,data_path[ch][i])==0){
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
	data_path[ch][n_data_pipes[ch]] = malloc(len);
	if(data_path[ch][n_data_pipes[ch]]==NULL){
		perror("ERROR in named_pipe_create calling malloc:");
		return -1;
	}
	strcpy(data_path[ch][n_data_pipes[ch]],full_path);
	// save the file descriptor and bump the counter
	data_fd[ch][n_data_pipes[ch]] = fd;
	n_data_pipes[ch]++;
	return 0;
}


static void* __request_listener_func(void* context)
{
	char buf[128];
	int ch = (int)context;

	while(running_flag[ch]){
		int bytes = read(request_fd[ch], buf, sizeof(buf));
		if(bytes>0){
			// successful read, make a new data pipe
			named_pipe_create(ch, buf);
			// also inform the server via callback if it's been set
			if(request_cb_func[ch]) request_cb_func[ch](ch, buf, bytes);
		}
		else if(bytes==0){
			// return of 0 means nobody is on the other end of the pipe
			// just sleep waiting for a client to start
			usleep(200000);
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


static void* __control_listener_func(void* context)
{
	char buf[128];
	int ch = (int)context;

	while(running_flag[ch]){
		int bytes = read(control_fd[ch], buf, sizeof(buf));
		// if we got a valid read and callback exists, execute it
		if(bytes>0){
			if(control_cb_func[ch]) control_cb_func[ch](ch, buf, bytes);
		}
		else if(bytes==0){
			// return of 0 means nobody is on the other end of the pipe
			// just sleep waiting for a client to start
			usleep(200000);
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


static int named_pipe_set_control_cb(int ch, void (*func)(int ch, char* string, int bytes))
{
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in named_pipe_set_control_cb, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	control_cb_func[ch]=func;
	return 0;
}


static int named_pipe_set_request_cb(int ch, void (*func)(int ch, char* string, int bytes))
{
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in named_pipe_set_request_cb, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	request_cb_func[ch]=func;
	return 0;
}


static int named_pipe_send_to_channel(int ch, char* data, int bytes)
{
	if(ch<0 || ch>MAX_CH){
		fprintf(stderr, "ERROR in named_pipe_send_to_channel, channel should be between 0 & %d\n", MAX_CH);
		return -1;
	}
	// go through all open data pipes. Also write to disconnected pipes, the
	// buffers won't fill up, write will just return 0. Keep track of success
	// and failures in the connected flag array.
	for(int i=0; i<n_data_pipes[ch]; i++){
		if(write(data_fd[ch][i], data, bytes)==bytes){
			// write was successfull, mark connection as true
			client_connected[ch][i]=1;
		}
		else if(client_connected[ch][i]){
			// warn if write failed but was successful in the past
			fprintf(stderr,"WARNING client %d disconnected\n",i);
			client_connected[ch][i]=0;
		}
	}
	return 0;
}


static void named_pipe_close(int ch)
{
	// nothing to do if not running
	if(!running_flag[ch]) return;

	// signal the request and control flags to stop
	running_flag[ch] = 0;
	n_data_pipes[ch] = 0;

	// close the data pipes
	for(int i=0; i<n_data_pipes[ch]; i++){
		close(data_fd[ch][i]);
		data_fd[ch][i]=0;
		remove(data_path[ch][i]);
		free(data_path[ch][i]);
		data_path[ch][i]=NULL;
		client_connected[ch][i]=0;
	}

	// close request and control pipes
	close(request_fd[ch]);
	close(control_fd[ch]);
	remove(request_path[ch]);
	remove(control_path[ch]);
	free(request_path[ch]);
	free(control_path[ch]);
	request_path[ch]=NULL;
	control_path[ch]=NULL;

	// free and close the root directory
	remove(channel_base_dir[ch]);
	free(channel_base_dir[ch]);
	channel_base_dir[ch]=NULL;

	// disable callbacks
	control_cb_func[ch]=NULL;
	request_cb_func[ch]=NULL;

	return;
}



static void named_pipe_close_all_channels(void)
{
	for(int i=0; i<MAX_CH; i++) named_pipe_close(i);
	return;
}

