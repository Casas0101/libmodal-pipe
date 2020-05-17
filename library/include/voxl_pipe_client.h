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


/**
 * @brief      Initializes a new dedicated pipe from the server for this app and
 *             starts a background pthread to read it.
 *
 *             First, this sends the client-specific "name" string to the
 *             server's request pipe at pipe_DIR/request. The server will
 *             respond by opening a new dedicated pipe for this client at the
 *             location pipe_DIR/name
 *
 *             This function waits up to a second for the server to make this
 *             pipe. It is then opened with the O_RDONLY for blocking reads and
 *             its file descripter is saved in the data_fd variable for the
 *             client to read.
 *
 *             Additionaly, this opens the pipe_DIR/control pipe with the
 *             O_WRONLY flag. Its file desriptor is saved to the control_fd[ch]
 *             variable for the user to send control commands to the server. The
 *             client can use the pipe_send_control() function as a helper to do
 *             this.
 *
 * @param[in]  ch        channel to initialize
 * @param      dir       The dir
 * @param      name      desired name of the dedicated pipe to be created
 * @param[in]  buf_size  The buffer size
 *
 * @return     0 on success, -1 on failure
 */
int pipe_client_init_channel(int ch, char* dir, char* name, int buf_len);


/**
 * @brief      assign a callback function to be called when new data is ready
 *
 *             The user-defined callback should return void and take 3 arguments
 *
 *             - The channel the data was received on. Although callback
 *               functions can be assigned individually for each channel, this
 *               allows a single callback to be assigned for all channels and
 *               still be able to differentiate which channel the message was
 *               received on.
 *
 *             - pointer to the data
 *
 *             - number of bytes read from the data pipe
 *
 * @param[in]  ch    channel to assign the callback to
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
int pipe_client_set_data_cb(int ch, void (*func)(int ch, char* data, int bytes));


/**
 * @brief      send a control command string to the server
 *
 *             Available valid strings are server-dependent. For example the
 *             "zero" string can be sent to voxl-hello-server to zero-out the
 *             current calibration. This file is intended to be a generic
 *             interface for clients to use to talk to a named-pipe interface so
 *             we don't pre-define strings here.
 *
 * @param[in]  ch           channel to send the command to
 * @param      control_cmd  The control string
 *
 * @return     0 on success, -1 on failure
 */
int pipe_client_send_control_cmd(int ch, char* control_cmd);


/**
 * @brief      closes and deinitializes a single channel
 *
 *             This signals the read thread to close and also closes any open
 *             file descriptors.
 *
 * @param[in]  ch    channel to close
 */
void pipe_client_close_channel(int ch);


/**
 * @brief      closes all open channels
 */
void pipe_client_close_all(void);



#ifdef __cplusplus
}
#endif