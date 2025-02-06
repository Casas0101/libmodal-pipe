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


// int32_t mpa_ion_buf_pool_predict_cam_frame_size(int h, int w, int format)
// {
    
//     return 0;
// }



int mpa_ion_buf_pool_alloc(mpa_ion_buf_pool_t* pool_ptr, uint32_t n_bufs, 
                           __attribute__((unused)) uint32_t size_bytes,
                           __attribute__((unused)) uint64_t gbm_flags)
{
    if (n_bufs > MPA_ION_BUF_POOL_MAX_SIZE){
        n_bufs = MPA_ION_BUF_POOL_MAX_SIZE;
    }

    for (uint32_t i = 0; i < n_bufs; i++)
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


mpa_ion_buf_t* mpa_ion_buf_pool_get_buf_info_by_id(mpa_ion_buf_pool_t* pool_ptr, int id)
{
    for(uint32_t i = 0; i < pool_ptr->n_bufs; i++)
    {
        if(pool_ptr->bufs[i].group_id == id)
        {
            return &pool_ptr->bufs[i];
        }
    }

    return NULL;
}



mpa_ion_buf_t* mpa_ion_buf_pool_claim_unused_buf(mpa_ion_buf_pool_t* pool_ptr)
{
    int num_unused = mpa_ion_buf_pool_get_num_unused(pool_ptr);

    printf("num_unsused: %d\n", num_unused);

    // check if any bufs are unused
    if (num_unused > 0)
    {
        for(uint32_t i = 0; i < pool_ptr->n_bufs; i++)
        {
            if(pool_ptr->in_use[i] == 0)
            {
                printf("found unsused at: %d, buf id: %d\n", i, pool_ptr->bufs[i].group_id);
                pool_ptr->in_use[i] = 1;
                return &pool_ptr->bufs[i];
            }
        }
    }
    // otherwise find the oldest buffer being used and free it
    else 
    {
        
    }
    return NULL;
}


int mpa_ion_buf_pool_get_num_unused(mpa_ion_buf_pool_t* pool_ptr)
{
    int unused_n = 0;

    for(uint32_t i = 0; i < pool_ptr->n_bufs; i++)
    {
        if(!pool_ptr->in_use[i])
        {
            unused_n++;
        }
    }

    return unused_n;
}


// mpa_ion_buf_t* pipe_validate_mpa_ion_buf_t(char* data, int bytes, int* n_packets, int* ion_fd, int recv_sock)
// {
//     // cast raw data from buffer to an mpa_ion_buf_t array so we can read data
//     // without memcpy. Also write out packets read as 0 until we validate data.
//     mpa_ion_buf_t* new_ptr = (mpa_ion_buf_t*) data;
//     *n_packets = 0;

//     // basic sanity checks
//     if(bytes<0){
//         fprintf(stderr, "ERROR validating ion buf data received through pipe: number of bytes = %d\n", bytes);
//         return NULL;
//     }
//     if(data==NULL){
//         fprintf(stderr, "ERROR validating ion buf data received through pipe: got NULL data pointer\n");
//         return NULL;
//     }
//     if(bytes%sizeof(mpa_ion_buf_t)){
//         fprintf(stderr, "ERROR validating ion buf data received through pipe: read partial packet\n");
//         fprintf(stderr, "read %d bytes, but it should be a multiple of %zu\n", bytes, sizeof(mpa_ion_buf_t));
//         return NULL;
//     }

//     // calculate number of packets locally until we validate each packet
//     int n_packets_tmp = bytes/sizeof(mpa_ion_buf_t);

//     // check if any packets failed the magic number check
//     int i, n_failed = 0;
//     for(i=0;i<n_packets_tmp;i++){
//         if(new_ptr[i].magic_number != MPA_ION_BUFFER_MAGIC_NUMBER) n_failed++;
//     }
//     if(n_failed>0){
//         fprintf(stderr, "ERROR validating ion buf data received through pipe: %d of %d packets failed\n", n_failed, n_packets_tmp);
//         return NULL;
//     }

//     // if we get here, all good. Write out the number of packets read and return
//     // the new cast pointer. It's the same pointer the user provided but cast to
//     // the right type for simplicity and easy of use.
//     *n_packets = n_packets_tmp;
//     return new_ptr;
// }



