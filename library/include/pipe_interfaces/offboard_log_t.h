/*******************************************************************************
 * Copyright 2026 ModalAI Inc.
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

#ifndef OFFBOARD_LOG_T_H
#define OFFBOARD_LOG_T_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

////////////////////////////////////////////////////////////////////////////////
// Offboard VFC Log Data
////////////////////////////////////////////////////////////////////////////////

/**
 * Unique 32-bit number used to signal the beginning of a data packet while
 * parsing a data stream.
 */
#include "magic_number.h"
#ifndef OFFBOARD_LOG_MAGIC_NUMBER
#error "OFFBOARD_LOG_MAGIC_NUMBER not defined!"
#endif

/**
 * Offboard VFC submodes
 */
typedef enum offboard_vfc_submode_t {
    NONE,
    THRUST_ATTITUDE,
    ALTITUDE_ATTITUDE,
    ALTITUDE_FLOW,
    POSITION,
    TRAJ,
    VFC_BACKTRACK,
    VFC_MAX_SUBMODES
} offboard_vfc_submode_t;

#define OFFBOARD_LOG_VERSION 8

/**
 * This is the data structure for offboard VFC logging, containing comprehensive
 * flight controller state including attitude, position, velocity, and diagnostics.
 */
typedef struct offboard_log_t {
    uint32_t magic_number;      ///< Unique 32-bit number for packet sync

    uint8_t packet_version;
    int64_t timestamp_ns;

    int8_t submode;
    int8_t desired_submode;

    float hover_thrust;
    float thrust_des;
    float roll_des;
    float pitch_des;
    float yaw_des;
    float yaw_rate_des;

    float q0_des;
    float q1_des;
    float q2_des;
    float q3_des;

    float of_x;
    float of_y;
    float of_z;

    float of_x_des;
    float of_y_des;
    float of_z_des;

    float of_vx;
    float of_vy;
    float of_vz;

    float of_vx_des;
    float of_vy_des;
    float of_vz_des;

    float vio_x;
    float vio_y;
    float vio_z;

    float vio_x_des;
    float vio_y_des;
    float vio_z_des;

    float vio_vx;
    float vio_vy;
    float vio_vz;

    float vio_vx_des;
    float vio_vy_des;
    float vio_vz_des;

    uint16_t raw_rc_chans[8];

    bool altitude_ok;
    bool flow_ok;
    bool position_ok;

    bool armed;

    // Backtrack diagnostic log data
    float t0_backtrack;
    bool backtrack_desired;
    bool turtle_mode;
    bool forced_transition_to_offboard;
    int backtrack_storage_index;
    bool backtrack_wraparound;
    int backtrack_data_size;

    // VIO log data
    int32_t vio_quality;
    uint16_t vio_n_feature_points;
    uint8_t vio_state;

    float loop_time; ///< VFC loop time in seconds

} __attribute__((packed)) offboard_log_t;

/**
 * You don't have to use this read buffer size, but it is HIGHLY recommended to
 * use a multiple of the packet size so that you never read a partial packet
 * which would throw the reader out of sync.
 */
#define OFFBOARD_LOG_RECOMMENDED_READ_BUF_SIZE (sizeof(offboard_log_t) * 10)

/**
 * @brief      Use this to simultaneously validate that the bytes from a pipe
 *             contains valid data, find the number of valid packets
 *             contained in a single read from the pipe, and cast the raw data
 *             buffer as a offboard_log_t* for easy access.
 *
 * @param[in]  data       pointer to pipe read data buffer
 * @param[in]  bytes      number of bytes read into that buffer
 * @param[out] n_packets  number of valid packets received
 *
 * @return     Returns the same data pointer provided by the first argument, but
 *             cast to an offboard_log_t* struct for convenience. If there was an
 *             error then NULL is returned and n_packets is set to 0
 */
offboard_log_t* pipe_validate_offboard_log_t(char* data, int bytes, int* n_packets);

#ifdef __cplusplus
}
#endif

#endif // OFFBOARD_LOG_T_H
