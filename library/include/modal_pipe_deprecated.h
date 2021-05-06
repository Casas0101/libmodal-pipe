/*******************************************************************************
 * Copyright 2021 ModalAI Inc.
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

#ifndef MODAL_PIPE_DEPRECATED
#define MODAL_PIPE_DEPRECATED

#ifdef __cplusplus
extern "C" {
#endif

#include <modal_pipe_common.h>
#include <modal_pipe_interfaces.h>


////////////////////////////////////////////////////////////////////////////////
// Deprecated Functions
////////////////////////////////////////////////////////////////////////////////

/**
 * DEPRECATED!! please use pipe_server_create_pipe() instead!
 *
 * @brief      Initialize an set up a single channel to advertize a specified
 *             topic.
 *
 *             The provided topic name can be a short name or a complete path.
 *
 *             A short name, e.g. "imu0", will be automatically expanded to a
 *             complete path "/run/mpa/imu0/" if the string does not begin with
 *             a "/". If you are on a platform such as Android that doesn't have
 *             a /run/ directory or you wish to put the topic somewhere else in
 *             the file system, then you can provide a complete path beginning
 *             and ending with "/".
 *
 *             This will create the complete topic directory including all
 *             necessary parent directories.
 *
 *             Up to 16 channels are supported for simultaneous use. This
 *             channel number has nothing to do with the client channel. It is
 *             only a way to index and differentiate between multiple open
 *             topics.
 *
 *             Within the complete topic directory this function will create a
 *             request pipe for clients to send requests to. This also starts a
 *             lightweight pthread to service the request pipe.
 *
 *             This will also create a "pid" pipe in the topic directory and a
 *             thread to service it. From that pipe, other users or clients can
 *             read the PID of the process that created the topic, allowing them
 *             to shut down or monitor the state of the topic. See
 *             modal-kill-pipe.
 *
 *             Extra features can be turned on/off with the flags field.
 *             Currently only one extra feature is supported: the control pipe:
 *
 *             SERVER_FLAG_EN_CONTROL_PIPE
 *
 *             By enabling the control pipe, an extra pipe is opened alongside
 *             the "request" pipe with the static name "control". Clients can
 *             send anything into this control pipe and the server can read the
 *             data via callback set by pipe_server_set_control_cb(). An example
 *             of this use case is the IMU calibrator app (a client) tells the
 *             voxl-imu-server to go into calibration mode by sending the
 *             "START_CALIBRATION" string into a control pipe.
 *
 *             SERVER_FLAG_EN_DEBUG_PRINTS
 *
 *             Enables extra debug info to be printed for debugging of the pipe
 *             interface.
 *
 *             SERVER_FLAG_EN_INFO_PIPE
 *
 *             Enables an extra "info" pipe where client can read static
 *             information. Set this information string with
 *             pipe_server_set_info_string().
 *
 * @param[in]  ch     channel to init (0-15)
 * @param[in]  topic  short topic name or complete path
 * @param[in]  flags  extra feature flags
 *
 * @return     0 on success, -1 on failure
 */
__attribute__((deprecated("\nPlease use pipe_server_create_pipe instead")))
int pipe_server_init_channel(int ch, const char* topic, int flags);


/**
 * DEPRECATED Please use pipe_server_close_all() instead
 *
 * @brief      closes and deinitializes all channels
 *
 *             This removes the named pipes from the file system so clients are
 *             informed the server has closed. If a client want to reconnect to
 *             the server after this they must send a new request.
 */
__attribute__((deprecated("\nPlease use pipe_server_close_all() instead")))
void pipe_server_close_all_channels(void);


/**
 * DEPRECATED, info files now contain JSON, use pipe_server_update_info_json() instead
 *
 * @brief      Set the string that will be made available by the info pipe.
 *
 *             Note: this string is meant for static data and should only be
 *             set once, it is possible to change after startup but you may
 *             encounter unexpected behavior
 *
 * @param[in]  ch        channel to set the string for.
 *
 * @param[in]  string    the string that will be saved to the channel
 *
 * @return     0 on success, -1 on failure.
 */
__attribute__((deprecated("\nPlease use pipe_server_update_info_json instead")))
int pipe_server_set_info_string(int ch, const char* string);


/**
 *DEPRECATED, please set the pipe size in the pipe_info_t struct when creating the pipe instead.
 *
 * @brief      set the default pipe size that will be created when a new client
 *             connects to the specified channel.
 *
 *             The linux kernel makes pipes 64k long by default which is too
 *             small for high-data applications such as sending cameras frames.
 *             Servers which send large data packets should create pipes for
 *             clients with a more reasonable size settable by this function.
 *             Pipes can be resized later on a per-client basis with
 *             pipe_server_set_pipe_size(int ch, int client_id);
 *
 *             Pipes usually default to 64k depending on your platform. This may
 *             be too small for some applications, particularly camera frames.
 *
 *             There is an equivalent function pipe_client_get_pipe_size() to
 *             allow clients to check this information too.
 *
 *             Usually the kernel will "round up" to the next exponent of 2 so
 *             you may get a pipe size that's larger than requested. If you
 *             request a size that's too large and the kernel rejects the
 *             request, then the pipe size will remain the same. The linux
 *             kernel seems to set a limit at 256MiB but you shouldn't need a
 *             pipe that big. 4MiB is reasonable for sending VGA image streams,
 *             16MiB is reasonable for sending 4k images.
 *
 *             Since the kernel will round-up anyway, you might as well just
 *             request a nice even size, e.g. 1,2,4,8,16,32,64,128, or 256Mib.
 *
 *             e.g. to set the pipe size to 16MiB use size_bytes = 16*1024*1024;
 *
 *             Set size_bytes=0 to disable setting the pipe size and let the
 *             kernel make pipes with the kernel default (usually 64k).
 *
 * @param[in]  ch    channel to set the default for.
 *
 * @return     0 on success, -1 on failure. Note that this function will succeed
 *             in setting the default to an unreasonable value, but this doens't
 *             mean the kernel will respect that number and let the pipes be
 *             resized as expected.
 */
__attribute__((deprecated("\nplease set the pipe size in the pipe_info_t struct when creating the pipe instead")))
int pipe_server_set_default_pipe_size(int ch, int size_bytes);


/**
 * @brief      Assign a callback function to be called when a new client is
 *             added automatically as a result of a request coming in on the
 *             request pipe.
 *
 *             This is entirely optional since a new data pipe will be created
 *             automatically before this callback is executed. This exists so
 *             that the server can be aware when new clients connect and
 *             initialize hardware as necessary.
 *
 *             The user-defined callback should return void and take 4 arguments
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
 *             - client id of the newly added client
 *
 * @param[in]  ch    channel to assign the callback to (0-15)
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
typedef void server_request_cb(int ch, char* string, int bytes, int client_id, void* context);
__attribute__((deprecated("\nplease use pipe_server_set_connect_cb() instead")))
int pipe_server_set_request_cb(int ch, server_request_cb* cb, void* context);



#ifdef __cplusplus
}
#endif

#endif // MODAL_PIPE_DEPRECATED
