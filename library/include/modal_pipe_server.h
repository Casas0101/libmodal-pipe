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

#ifndef MODAL_PIPE_SERVER_H
#define MODAL_PIPE_SERVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <modal_pipe_common.h>

// Flags parsed to pipe_server_init_channel() to control behavior.
// Currently there is only one flag, more may be added later.
#define SERVER_FLAG_EN_CONTROL_PIPE		(1<<0)


// enum used to describe to the server the state of individual clients.
typedef enum pipe_client_state_t{
	CLIENT_UNINITIALIZED	= 0, // client doesnt exist yet, no request has been made.
	CLIENT_INITIALIZED		= 1, // new pipe has been made for the client, but no data has been transfered yet
	CLIENT_CONNECTED		= 2, // client has connected and has opened the pipe for reading
	CLIENT_DISCONNECTED		= 3  // Server tried to write to the client but client didn't have the pipe open for reading
} pipe_client_state_t;


/**
 * @brief      Initialize an set up a single channel. Up to 16 channels are
 *             supported for simultaneous use. This channel number has nothing
 *             to do with the client channel. It is only a way to index and
 *             differentiate between multiple open interfaces.
 *
 *             This will create the user-specified directory and within it
 *             create a request pipe for clients to send requests to. This also
 *             starts a lightweight pthread to service the request pipe.
 *
 *             The directory string dir MUST end in a trailing '/' character
 *             followed by the usual null terminator. This function will create
 *             all necessary parent directories if missing.
 *
 *             Extra features can be turned on/off with the flags field.
 *             Currently only one extra feature is supported: the control pipe:
 *
 *             SERVER_FLAG_EN_CONTROL_PIPE
 *
 *             By enabling the control pipe, a an extra pipe is opened alongside
 *             the "request" pipe with the static name "control". Clients can
 *             send anything into this control pipe and the server can read the
 *             data via callback set by pipe_server_set_control_cb(). An example
 *             of this use case is the IMU calibrator app (a client) tells the
 *             voxl-imu-server to go into calibration mode by sending the
 *             "START_CALIBRATION" string into a control pipe.
 *
 * @param[in]  ch     channel to init (0-15)
 * @param[in]  dir    The directory to create to house the pipes
 * @param[in]  flags  extra feature flags
 *
 * @return     0 on success, -1 on failure
 */
int pipe_server_init_channel(int ch, const char* dir, int flags);


/**
 * @brief      Manually add a new client and named pipe for sending data out.
 *
 *             This is usually called automatically when a new request
 *             comes in so the server doesn't have to do this themselves. This
 *             function is make available if the server needs to create a
 *             default data pipe that is open without the need for a client
 *             requesting it.
 *
 * @param[in]  ch    channel to add a dedicated pipe to (0-15)
 * @param      name  The name of the pipe
 *
 * @return     ID number of newly added client, or -1 on failure.
 */
int pipe_server_add_client(int ch, const char* name);


/**
 * @brief      assign a callback function to be called when a message is
 *             received on a control pipe
 *
 *             The user-defined callback should return void and take 3 arguments
 *
 *             - The channel the control message was received on. Although
 *               callback functions can be assigned individually for each
 *               channel, this allows a single callback to be assigned for all
 *               channels and still be able to differentiate which channel the
 *               message was received on.
 *
 *             - string as read from the control pipe
 *
 *             - number of bytes read fom the control pipe
 *
 * @param[in]  ch    channel to assign the callback to (0-15)
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
int pipe_server_set_control_cb(int ch, void (*func)(int ch, char* string, int bytes));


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
int pipe_server_set_request_cb(int ch, void (*func)(int ch, char* string, int bytes, int client_id));


/**
 * @brief      Assign a callback function to be called when a new client
 *             disconnects
 *
 *             This is entirely optional and only present if there server wishes
 *             to be aware of when client disconnect. Note that the server
 *             interface won't be aware that a client has disconnected until the
 *             server tries to write to it.
 *
 *             The user-defined callback should return void and take 3 arguments
 *
 *             - The channel the client disconnected from. Although callback
 *               functions can be assigned individually for each channel, this
 *               allows a single callback to be assigned for all channels and
 *               still be able to differentiate which channel the message was
 *               received on.
 *
 *             - client id that disconnected
 *
 *             - name of the client
 *
 * @param[in]  ch    channel to assign the callback to (0-15)
 * @param[in]  func  The function pointer
 *
 * @return     0 on success, -1 on failure
 */
int pipe_server_set_disconnect_cb(int ch, void (*func)(int ch, int client_id, char* name));



/**
 * @brief      send data to all clients in one channel
 *
 * @param[in]  ch     channel to send to (0-15)
 * @param[in]  data   pointer to data to send
 * @param[in]  bytes  number of byes to send
 *
 * @return     0 on success, -1 on failure
 */
int pipe_server_send_to_channel(int ch, char* data, int bytes);


/**
 * @brief      send data to all clients in one channel
 *
 * @param[in]  ch         channel to send to (0-15)
 * @param[in]  client_id  client to send to (0-15)
 * @param[in]  data       pointer to data to send
 * @param[in]  bytes      number of byes to send
 *
 * @return     0 on success, -1 on failure
 */
int pipe_server_send_to_client(int ch, int client_id, char* data, int bytes);


/**
 * @brief      check the state of a particular client
 *
 * @param[in]  ch         The channel to check
 * @param[in]  client_id  The client id to check
 *
 * @return     The pipe client state, see pipe_client_state_t
 */
pipe_client_state_t pipe_server_get_client_state(int ch, int client_id);


/**
 * @brief      fetch the number of clients connected to a particular channel
 *
 *             This includes Connected and disconnected clients.
 *
 * @param[in]  ch    channel to check
 *
 * @return     The total number of Connected AND Disconnected clients
 */
int pipe_server_get_num_clients(int ch);


/**
 * @brief      get the client id associated with a certain name
 *
 * @param[in]  ch    channel to check in
 * @param      name  The desired name
 *
 * @return     Returns the associate client id if it exists, otherwise -1
 */
int pipe_server_get_client_id_from_name(int ch, char* name);


/**
 * @brief      get the name associated with a particular client is
 *
 * @param[in]  ch         channel to check in
 * @param      client_id  The desired client id
 *
 * @return     Returns the associate name as a string if it exists, otherwise
 *             NULL
 */
char* pipe_server_get_client_name_from_id(int ch, int client_id);


/**
 * @brief      closes and deinitializes a single channel
 *
 *             This removes the named pipes from the file system so clients are
 *             informed the server has closed. If a client want to reconnect to
 *             the server after this they must send a new request.
 *
 * @param[in]  ch    channel to close (0-15)
 */
void pipe_server_close_channel(int ch);


/**
 * @brief      closes and deinitializes all channels
 *
 *             This removes the named pipes from the file system so clients are
 *             informed the server has closed. If a client want to reconnect to
 *             the server after this they must send a new request.
 */
void pipe_server_close_all_channels(void);


#ifdef __cplusplus
}
#endif

#endif // MODAL_PIPE_SERVER_H