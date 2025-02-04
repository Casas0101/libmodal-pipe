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

#include <stdio.h>      // for fprintf
#include <stdlib.h>     // for fprintf
#include <sys/socket.h>

#include <modal_pipe_buffers.h>
#include <modal_pipe_server.h>


int32_t mpa_ion_buf_pool_predict_cam_frame_size(int h, int w, int format)
{
    
    return 0;
}




int mpa_ion_buf_pool_alloc(mpa_ion_buf_pool_t* pool_ptr, uint32_t n_bufs, uint32_t size_bytes, uint64_t gbm_flags)
{
    for (int i = 0; i < MPA_ION_BUF_POOL_MAX_SIZE; i++)
    {
        pool_ptr->bufs[i] = (mpa_ion_buf_t)MPA_ION_BUF_INITIALIZER;
        pool_ptr->bufs[i].group_id = i;
        pool_ptr->in_use[i] = 0;
        pool_ptr->n_client_references[i] = 0;
        pool_ptr->time_sent_to_clients_ns[i] = 0;
    }

    pool_ptr->n_bufs = n_bufs;
    pool_ptr->initialized = 1;

    return 0;
}




mpa_ion_buf_t* mpa_ion_buf_pool_claim_unused_buf(mpa_ion_buf_pool_t* pool_ptr)
{
    for(int i = 0; i < pool_ptr->n_bufs; i++)
    {
        // TODO use enum for use or unuse for more verbosity?
        if(pool_ptr->in_use[i] == 0)
        {
            pool_ptr->in_use[i] = 1;
            return &pool_ptr->bufs[i];
        }
    }

    return NULL;
}


// static void send_fd(int socket, int fd)
// {
//     struct msghdr msg = {0};
//     char buf[1] = {0};
//     struct iovec iov = { .iov_base = buf, .iov_len = 1 };

//     char control[CMSG_SPACE(sizeof(int))];
//     msg.msg_control = control;
//     msg.msg_controllen = sizeof(control);
//     msg.msg_iov = &iov;
//     msg.msg_iovlen = 1;

//     struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
//     cmsg->cmsg_level = SOL_SOCKET;
//     cmsg->cmsg_type = SCM_RIGHTS;
//     cmsg->cmsg_len = CMSG_LEN(sizeof(int));

//     *((int *) CMSG_DATA(cmsg)) = fd;

//     if (sendmsg(socket, &msg, 0) == -1) {
//         perror("sendmsg");
//         exit(EXIT_FAILURE);
//     }
// }

// int pipe_server_send_mpa_ion_buffer(int ch, int msg_fd, mpa_ion_buf_t* ion_buf)
// {
//     if(ch<0 || ch>=PIPE_SERVER_MAX_CHANNELS){
//         fprintf(stderr, "ERROR in %s, channel should be between 0 & %d\n", __FUNCTION__, PIPE_SERVER_MAX_CHANNELS-1);
//         return -1;
//     }
//     if(ion_buf==NULL){
//         fprintf(stderr, "ERROR in %s, received NULL ion buf pointer\n", __FUNCTION__);
//         return -1;
//     }

//     for(int i=0; i<c[ch].n_clients; i++){
//         send_fd(c[ch].client_sock_fd[i], msg_fd);
//     }

//     // set the magic number so the user doesn't have to
//     ion_buf->magic_number = MPA_ION_BUFFER_MAGIC_NUMBER;

//     return pipe_server_write(ch, (const void*)ion_buf, sizeof(mpa_ion_buf_t));
// }


static int recv_fd(int socket) {
    struct msghdr msg = {0};
    char buf[1];
    struct iovec iov = { .iov_base = buf, .iov_len = 1 };

    char control[CMSG_SPACE(sizeof(int))];
    msg.msg_control = control;
    msg.msg_controllen = sizeof(control);
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;

    if (recvmsg(socket, &msg, 0) == -1) {
        perror("recvmsg");
        exit(EXIT_FAILURE);
    }

    struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
    if (cmsg == NULL || cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS) {
        fprintf(stderr, "No file descriptor received\n");
        exit(EXIT_FAILURE);
    }

    return *((int *) CMSG_DATA(cmsg));
}


mpa_ion_buf_t* pipe_validate_mpa_ion_buf_t(char* data, int bytes, int* n_packets, int* ion_fd, int recv_sock)
{
    // cast raw data from buffer to an mpa_ion_buf_t array so we can read data
    // without memcpy. Also write out packets read as 0 until we validate data.
    mpa_ion_buf_t* new_ptr = (mpa_ion_buf_t*) data;
    *n_packets = 0;

    // basic sanity checks
    if(bytes<0){
        fprintf(stderr, "ERROR validating ion buf data received through pipe: number of bytes = %d\n", bytes);
        return NULL;
    }
    if(data==NULL){
        fprintf(stderr, "ERROR validating ion buf data received through pipe: got NULL data pointer\n");
        return NULL;
    }
    if(bytes%sizeof(mpa_ion_buf_t)){
        fprintf(stderr, "ERROR validating ion buf data received through pipe: read partial packet\n");
        fprintf(stderr, "read %d bytes, but it should be a multiple of %zu\n", bytes, sizeof(mpa_ion_buf_t));
        return NULL;
    }

    // calculate number of packets locally until we validate each packet
    int n_packets_tmp = bytes/sizeof(mpa_ion_buf_t);

    // check if any packets failed the magic number check
    int i, n_failed = 0;
    for(i=0;i<n_packets_tmp;i++){
        if(new_ptr[i].magic_number != MPA_ION_BUFFER_MAGIC_NUMBER) n_failed++;
    }
    if(n_failed>0){
        fprintf(stderr, "ERROR validating ion buf data received through pipe: %d of %d packets failed\n", n_failed, n_packets_tmp);
        return NULL;
    }

    *ion_fd = recv_fd(recv_sock);

    // if we get here, all good. Write out the number of packets read and return
    // the new cast pointer. It's the same pointer the user provided but cast to
    // the right type for simplicity and easy of use.
    *n_packets = n_packets_tmp;
    return new_ptr;
}



