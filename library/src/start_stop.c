/*******************************************************************************
 * Copyright 2019 ModalAI Inc.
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
#include <signal.h>
#include <string.h>
#include <stdlib.h>	// for system()
#include <unistd.h>	// for access()
#include <errno.h>
#include <limits.h>	// for PATH_MAX
#include <fcntl.h>

#include <modal_start_stop.h>
#include <modal_pipe_common.h>

#include "misc.h"


// this is an extern variable!!
volatile int main_running=0; // main() while loop should check this for shutdown

static int name_to_pid_file(const char* name, char* path)
{
	if(strlen(name)<=0){
		fprintf(stderr, "ERROR process name for PID file must be >=1 character long\n");
		return -1;
	}
	sprintf(path, "/run/%s.pid", name);
	return 0;
}

int make_pid_file(const char* name)
{
	// construct the full file path from desired name
	char path[PATH_MAX];
	if(name_to_pid_file(name, path)) return -1;

	// start by checking if a pid file exists
	if(access(path, F_OK ) == 0){
		fprintf(stderr,"ERROR: in make_pid_file, file already exists, a new one was not written\n");
		fprintf(stderr,"You have either called this function twice, or you need to \n");
		fprintf(stderr,"call kill_existing_process() BEFORE make_pid_file()\n");
		return 1;
	}

	// open new file for writing
	FILE* fd = fopen(path, "w");
	if(fd == NULL){
		perror("ERROR in make_pid_file");
		return -1;
	}
	pid_t current_pid = getpid();
	fprintf(fd,"%d",(int)current_pid);
	fflush(fd);
	fclose(fd);
	return 0;
}


int kill_existing_process(const char* name, float timeout_s)
{
	int old_pid, i, ret, num_checks;

	// sanity checks
	if(timeout_s<0.1f){
		fprintf(stderr, "ERROR in kill_existing_process, timeout_s must be >= 0.1f\n");
		return -4;
	}

	// construct the full file path from desired name
	char path[PATH_MAX];
	if(name_to_pid_file(name, path)) return -1;

	// start by checking if a pid file exists
	if(access(path, F_OK)){
		// PID file missing, nothing is running
		return 0;
	}
	if(access(path, W_OK)){
		fprintf(stderr, "ERROR, in kill_existing_process, don't have write access \n");
		fprintf(stderr, "to PID file. Existing process is probably running as root.\n");
		fprintf(stderr, "Try running 'sudo kill'\n");
		return -3;
	}
	// attempt to open PID file if it fails something very wrong with it
	FILE* fd = fopen(path, "r");
	if(fd==NULL){
		fprintf(stderr, "WARNING, in kill_existing_process, PID file exists but is not\n");
		fprintf(stderr, "readable. Attempting to delete it.\n");
		remove(path);
		return -2;
	}
	// try to read the current process ID
	ret=fscanf(fd,"%d", &old_pid);
	fclose(fd);
	if(ret!=1){
		// invalid contents, just delete pid file
		fprintf(stderr, "WARNING, in kill_existing_process, PID file exists but contains\n");
		fprintf(stderr, "invalid contents. Attempting to delete it.\n");
		remove(path);
		return -2;
	}

	// if the file didn't contain a PID number, remove it and
	// return -2 indicating weird behavior
	if(old_pid == 0){
		fprintf(stderr, "WARNING, in kill_existing_process, PID file exists but contains\n");
		fprintf(stderr, "invalid contents. Attempting to delete it.\n");
		remove(path);
		return -2;
	}

	// check if it's our own pid, if so return 0
	if(old_pid == (int)getpid()) return 0;

	// now see if the process for the read pid is still running
	if(getpgid(old_pid) < 0){
		// process not running, remove the pid file
		remove(path);
		return 0;
	}

	printf("exising instance of %s found, attempting to stop it\n", name);

	// process must be running, attempt a clean shutdown
	if(kill((pid_t)old_pid, SIGINT)==-1){
		if(errno==EPERM){
			fprintf(stderr, "ERROR in kill_existing_process, insufficient permissions to stop\n");
			fprintf(stderr, "an existing process which is probably running as root.\n");
			fprintf(stderr, "Try running 'sudo kill' to stop it.\n\n");
			return -3;
		}
		remove(path);
		return -2;
	}

	// check every 0.1 seconds to see if it closed
	num_checks=timeout_s/0.1f;
	for(i=0; i<=num_checks; i++){
		// check if PID has stopped
		if(getpgid(old_pid)==-1){
			// succcess, it shut down properly
			remove(path);
			return 1;
		}
		else usleep(100000);
	}

	// otherwise force kill the program if the PID file never got cleaned up
	kill((pid_t)old_pid, SIGKILL);
	for(i=0; i<=num_checks; i++){
		// check if PID has stopped
		if(getpgid(old_pid)==-1){
			// succcess, it shut down properly
			remove(path);
			return 1;
		}
		else usleep(100000);
	}

	// delete the old PID file if it was left over
	remove(path);
	// return -1 indicating the program had to be killed
	fprintf(stderr, "WARNING in kill_existing_process, process failed to\n");
	fprintf(stderr, "close cleanly and had to be killed.\n");
	return -1;
}


int remove_pid_file(const char* name)
{
	// construct the full file path from desired name
	char path[PATH_MAX];
	if(name_to_pid_file(name, path)) return -1;

	// if PID file exists, remove it
	if(access(path, F_OK ) == 0) return remove(path);
	return 0;
}


static void segfault_handler(__attribute__ ((unused)) int signum, __attribute__ ((unused)) siginfo_t *info, __attribute__ ((unused)) void *context)
{
	fprintf(stderr, "Fault address: %p\n", info->si_addr);
	switch (info->si_code){
	case SEGV_MAPERR:
		fprintf(stderr, "Address not mapped.\n");
		break;
	case SEGV_ACCERR:
		fprintf(stderr, "Access to this address is not allowed.\n");
		break;
	default:
		fprintf(stderr, "Unknown reason.\n");
		break;
	}
	main_running=0;

	// reset the signal handler to prevent infinite loop, this shouldn't be,
	// necessary with the SA_RESETHAND flag but is on some platforms
	struct sigaction action;
	action.sa_sigaction = NULL;
	sigemptyset(&action.sa_mask);
	action.sa_flags = SA_SIGINFO | SA_RESETHAND;
	action.sa_handler = NULL;
	if(sigaction(SIGSEGV, &action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return;
	}

	return;
}


static void shutdown_signal_handler(int signo)
{
	switch(signo){
	case SIGINT: // normal ctrl-c shutdown interrupt
		main_running=0;
		fprintf(stderr, "\nreceived SIGINT Ctrl-C\n");
		break;
	case SIGTERM: // catchable terminate signal
		main_running=0;
		fprintf(stderr, "\nreceived SIGTERM\n");
		break;
	case SIGHUP:
		// terminal closed or disconnected, carry on anyway
		fprintf(stderr, "\nreceived SIGHUP, continuing anyway\n");
		break;
	default:
		fprintf(stderr, "\nreceived signal %d\n", signo);
		break;
	}
	return;
}


int enable_signal_handler(void)
{
	// make the sigaction struct for shutdown signals
	// sa_handler and sa_sigaction is a union, only set one
	struct sigaction action;
	action.sa_handler = shutdown_signal_handler;
	sigemptyset(&action.sa_mask);
	action.sa_flags = 0;

	// set actions
	if(sigaction(SIGINT, &action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGTERM, &action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGHUP, &action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}

	// different handler for segfaults
	// here we want SIGINFO too so we use sa_sigaction intead of sa_handler
	// also use RESETHAND to stop infinite loops (doesn't work on all platforms)
	struct sigaction seg_action;
	sigemptyset(&seg_action.sa_mask);
	seg_action.sa_flags = SA_SIGINFO | SA_RESETHAND;
	seg_action.sa_sigaction = segfault_handler;

	// set action
	if(sigaction(SIGSEGV, &seg_action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	return 0;
}


int disable_signal_handler(void)
{
	// reset all to defaults
	struct sigaction action;
	action.sa_handler = SIG_DFL;

	if(sigaction(SIGINT, &action, NULL)<0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGTERM, &action, NULL)<0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGABRT, &action, NULL) < 0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGHUP, &action, NULL)<0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	if(sigaction(SIGSEGV, &action, NULL)<0){
		fprintf(stderr, "ERROR: failed to set sigaction\n");
		return -1;
	}
	return 0;
}


int kill_pipe_server_process(const char* dir, float timeout_s)
{
	// validity checking
	int dirlen = strlen(dir);
	if(dirlen<1){
		fprintf(stderr, "ERROR in %s, empty directory string provided\n", __FUNCTION__);
		return -4;
	}
	if(dirlen>=MODAL_PIPE_MAX_DIR_LEN){
		fprintf(stderr, "ERROR in %s, directory string is too long\n", __FUNCTION__);
		return -4;
	}
	if(dir[dirlen-1]!='/'){
		fprintf(stderr, "ERROR in %s, directory string should end in '/'\n", __FUNCTION__);
		return -4;
	}
	if(timeout_s<0.1f){
		fprintf(stderr, "ERROR in %s timeout_s must be >= 0.1f\n", __FUNCTION__);
		return -4;
	}


	// construct the path to pid pipe
	char pid_path[MODAL_PIPE_MAX_PATH_LEN];
	strcpy(pid_path, dir);
	strcat(pid_path,"pid");

	// start by checking if a pid file exists
	if(access(pid_path, F_OK)){
		// PID file missing, nothing is running
		_remove_recursive(dir);
		return 0;
	}

	// open pipe and check for error
	int fd = open(pid_path, O_RDONLY);
	if(fd < 0){
		perror("failed to open pid pipe");
		_remove_recursive(dir);
		return -2;
	}

	// read data from the pipe
	char buf[64];
	int num_bytes = read(fd, buf, 64);
	close(fd);
	if(num_bytes<1){
		fprintf(stderr, "WARNING in %s, PID pipe exists but contains unreadable data\n", __FUNCTION__);
		_remove_recursive(dir);
		return -2;
	}

	// try to read the current process ID
	int old_pid;
	int ret = sscanf(buf,"%d", &old_pid);
	if(ret!=1){
		// invalid contents, just delete pid file
		fprintf(stderr, "WARNING in %s, PID pipe exists but contains unreadable data\n", __FUNCTION__);
		_remove_recursive(dir);
		return -2;
	}

	// now see if the process for the read pid is still running
	if(getpgid(old_pid) < 0){
		// process not running
		fprintf(stderr, "WARNING in %s, PID pipe exists but value points to process that's not running\n", __FUNCTION__);
		_remove_recursive(dir);
		return 0;
	}

	// process must be running, attempt a clean shutdown
	if(kill((pid_t)old_pid, SIGINT)==-1){
		if(errno==EPERM){
			fprintf(stderr, "ERROR in %s, insufficient permissions to stop\n", __FUNCTION__);
			fprintf(stderr, "an existing process which is probably running as root.\n");
			_remove_recursive(dir);
			return -3;
		}
		_remove_recursive(dir);
		return -2;
	}

	// check every 0.1 seconds to see if it closed
	int num_checks=timeout_s/0.1f;
	int i;
	for(i=0; i<=num_checks; i++){
		// check if PID has stopped
		if(getpgid(old_pid)==-1){
			// succcess, it shut down properly
			_remove_recursive(dir);
			return 1;
		}
		else usleep(100000);
	}

	// otherwise force kill the program if the PID file never got cleaned up
	kill((pid_t)old_pid, SIGKILL);
	for(i=0; i<=num_checks; i++){
		// check if PID has stopped
		if(getpgid(old_pid)==-1){
			// succcess, it shut down properly
			_remove_recursive(dir);
			return 1;
		}
		else usleep(100000);
	}

	// return -1 indicating the program had to be killed
	fprintf(stderr, "WARNING in %s, process failed to close cleanly and had to be killed.\n", __FUNCTION__);
	_remove_recursive(dir);
	return -1;
}