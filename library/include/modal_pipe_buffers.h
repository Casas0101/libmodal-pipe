/*******************************************************************************
 * Copyright 2025 ModalAI Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 3 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 ******************************************************************************/



#ifndef MODAL_PIPE_BUFFER_H
#define MODAL_PIPE_BUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <modal_pipe_common.h>
#include <modal_pipe_interfaces.h>
#include <pthread.h>

#include <stdint.h>
#include <linux/android/binder.h>




#define MPA_ION_BUF_INITIALIZER {         \
    .magic_number = 0,                    \
    .group_id = -1,                       \
    .vaddress = NULL,                     \
    .fd = -1,                             \
    .consumerFlags = 0,                   \
    .size = 0,                            \
    .width = 0,                           \
    .height = 0,                          \
    .stride = 0,                          \
    .slice = 0,                           \
    .format = 0,                          \
    .reserved1 = 0,                       \
    .reserved2 = 0,                       \
    .reserved3 = 0,                       \
    .reserved4 = 0                        \
}


#define MPA_ION_BUF_POOL_MAX_SIZE 64

typedef struct mpa_ion_buf_pool_t {
	uint32_t		initialized;
	mpa_ion_buf_t	bufs[MPA_ION_BUF_POOL_MAX_SIZE];
	uint32_t		n_bufs;
	uint32_t		in_use[MPA_ION_BUF_POOL_MAX_SIZE];
	uint32_t		n_client_references[MPA_ION_BUF_POOL_MAX_SIZE];
	int64_t			time_sent_to_clients_ns[MPA_ION_BUF_POOL_MAX_SIZE];
	pthread_mutex_t	pool_mtx;
} mpa_ion_buf_pool_t;


////////////////////////////////////////////////////////////////////////////////
// General function for allocating buffer pools, mostly used by camera server
////////////////////////////////////////////////////////////////////////////////



/**
 * @brief      use GBM to predict how big an ION buffer needs to be for a certain
 * camera frame size and format.
 *
 * use before allocating buffers to see how big they need to be.
 *
 * @param[in]  h       height
 * @param[in]  w       width
 * @param[in]  format  see IMAGE_FORMAT_YUV422 etc in modal_pipe_interfaces.h
 *
 * @return     size in bytes on success, -1 on failure
 */
int32_t mpa_ion_buf_pool_predict_cam_frame_size(int h, int w, int format);


/**
 * @brief      allocate an entire pool of buffers
 *
 * @param      pool_ptr    The pool pointer
 * @param[in]  n_bufs      The n bufs
 * @param[in]  size_bytes  The size bytes
 * @param[in]  gbm_flags   The gbm flags
 *
 * @return     { description_of_the_return_value }
 */
int mpa_ion_buf_pool_alloc(
	mpa_ion_buf_pool_t* pool_ptr,
	uint32_t n_bufs,
	uint32_t size_bytes,
	uint64_t gbm_flags);

/**
 * @brief      frees all memory in a buffer pool and resets the pool struct back
 *             to zeros.
 *
 * @param      pool_ptr  pointer to your pool struct to free
 *
 * @return     0 on success, -1 on failure
 */
int mpa_ion_buf_pool_free(mpa_ion_buf_pool_t* pool_ptr);


int mpa_ion_buf_flag_as_unused_by_id(mpa_ion_buf_pool_t* pool_ptr, int id);
// used at the end of hal3 camera frame callback
int mpa_ion_buf_flag_as_unused_by_vaddress(mpa_ion_buf_pool_t* pool_ptr, void* vaddress);


/**
 * @brief      Fetch the pointer to an ion buf either by ID or address.
 *
 *             Be careful not to modify the data as it points to the original
 *             pool. This should be used to inspect the buffer data. For
 *             example, when HAL3 returns a camera frame it provides the
 *             vaddress in the callback. we can use that to look up which buffer
 *             from our pool was used.
 *
 * @param      pool_ptr  The pool pointer
 * @param[in]  id        The identifier
 *
 * @return     { description_of_the_return_value }
 */
mpa_ion_buf_t* mpa_ion_buf_pool_get_buf_info_by_id(mpa_ion_buf_pool_t* pool_ptr, int id);
mpa_ion_buf_t* mpa_ion_buf_pool_get_buf_info_by_vaddress(mpa_ion_buf_pool_t* pool_ptr, void* vaddress);


/**
 * @brief      This is how to get the next available unused buffer for use.
 *
 *             It flags the buffer as used and will not be flagged as unused
 *             until a flag_as_unused* function is called.
 *
 * @param      pool_ptr  The pool pointer
 * @param      vaddress  The vaddress
 *
 * @return     pointer to the next available buffer or -1 on failure
 */
mpa_ion_buf_t* mpa_ion_buf_pool_claim_unused_buf(mpa_ion_buf_pool_t* pool_ptr);


/**
 * @brief      helper function to get the number of unused buffers in a pool
 *             that are ready to be claimed.
 *
 * @param      pool_ptr  The pool pointer
 *
 * @return     number of unused buffers or -1 on error
 */
int mpa_ion_buf_pool_get_num_unused(mpa_ion_buf_pool_t* pool_ptr);



////////////////////////////////////////////////////////////////////////////////
// Functions used by camera server to send ion buffers to clients
////////////////////////////////////////////////////////////////////////////////

/**
 * We recommend ion buffer servers use small pipes, a single 4k page is plenty.
 */
#define MPA_ION_BUF_RECOMMENDED_PIPE_SIZE   (4 * 1024)

int pipe_server_write_ion_buffer(int ch, mpa_ion_buf_t* ion_buf);



////////////////////////////////////////////////////////////////////////////////
// Functions used by clients like voxl-open-vins-server to get ion buffers from camera server
////////////////////////////////////////////////////////////////////////////////



#define MPA_ION_BUF_RECOMMENDED_READ_BUF_SIZE   (sizeof(mpa_ion_buf_t) * 10)

mpa_ion_buf_t* pipe_validate_mpa_ion_buf_t(char* data, int bytes, int* n_packets, int* ion_fd, int recv_sock);


/**
 * @brief      Sends buffer data back to the server that originally provided an
 *             ION buffer over MPA indicating to the server that the buffer is
 *             now unused by the the client and can safely be flagged as free to
 *             use again by the server.
 *
 * @param[in]  ch       { parameter_description }
 * @param      buf_ptr  The buffer pointer
 *
 * @return     0 on success, -1 on failure.
 */
int pipe_client_report_mpa_ion_buf_unused(int ch, mpa_ion_buf_t* buf_ptr);


#ifdef __cplusplus
}
#endif

#endif // MODAL_PIPE_BUFFER_H
