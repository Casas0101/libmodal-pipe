/**
 * @brief  The common interface for camera server-client communication
 *
 */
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

#ifndef MODAL_CAMERA_SERVER_H
#define MODAL_CAMERA_SERVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * These are definitions describing the way camera frame data is passed through
 * the Modal Pipe Architecture. We recommend using the camera helper or stereo
 * helper features in modal_pipe_client.h
 */


/**
 * Unique 32-bit number used to signal the beginning of a data packet while
 * parsing a data stream. Spells "VOXL" in ASCII
 */
#define CAMERA_MAGIC_NUMBER (0x564F584C)

// The different frame formats that can be sent by a camera server.
#define IMAGE_FORMAT_RAW8           0
#define IMAGE_FORMAT_NV12           1
#define IMAGE_FORMAT_STEREO_RAW8    2
#define IMAGE_FORMAT_H264           3
#define IMAGE_FORMAT_H265           4
#define IMAGE_FORMAT_RAW16          5    // 16-bit image, for disparity or depth
#define IMAGE_FORMAT_NV21           6
#define IMAGE_FORMAT_JPG            7
#define IMAGE_FORMAT_YUV422         8
#define IMAGE_FORMAT_YUV420         9
#define IMAGE_FORMAT_RGB            10   // 24-bits per pixel


/**
 * The metadata for the camera image. One of these is sent before every frame
 */
typedef struct camera_image_metadata_t
{
	uint32_t magic_number;	///< set to CAMERA_MAGIC_NUMBER
	int64_t  timestamp_ns;	///< timestamp in apps-proc clock-monotonic of beginning of exposure
	int32_t  frame_id;		///< iterator from 0++ starting from first frame when server starts on boot
	int16_t  width;			///< image width in pixels
	int16_t  height;		///< image height in bytes
	int32_t  size_bytes;	///< size of the image, for stereo this is the size of both L&R together
	int32_t  stride;		///< bytes per row
	int32_t  exposure_ns;	///< exposure in microseconds
	int16_t  gain;			///< ISO gain (100, 200, 400, etc..)
	int16_t  format;		///< raw8, nv12, etc
	int32_t  reserved;
} __attribute__((packed)) camera_image_metadata_t;


/**
 * Send this packet to a camera server's control pipe to manually set the gain
 * and exposure if you are doing your own custom autoexposure.
 */
typedef struct set_camera_exposure_gain_packet_t
{
	uint32_t magic_number;	///< set to CAMERA_MAGIC_NUMBER
	uint32_t exposure_ns;	///< desired exposure time in nanoseconds
	int16_t gain;			///< ISO gain (100 200 400..) nearest valid value will be used
} __attribute__((packed)) set_camera_exposure_gain_packet_t;




#ifdef  __cplusplus
}
#endif

#endif // MODAL_CAMERA_SERVER_H
