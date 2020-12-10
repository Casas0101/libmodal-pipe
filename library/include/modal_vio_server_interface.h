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

/**
 * @brief      Common interface for vio server-client communication
 *
 *             VINS and QVIO servers may offer different algorithm-specific
 *             interfaces but should also offer this common generic interface
 *             for simple applications.
 *
 *             The variable names in the data structure for describing
 *             translations and rotations adhere to the following naming
 *             convention for clarity and readability.
 *
 *             Translations are written as T_A_wrt_B meaning the translation
 *             (position) of the origin of frame A with respect to frame B.
 *             Rotations are written as R_A_to_B meaning a rotation matrix which
 *             rotates a vector in the coordinate frame of A to be represented
 *             as a vector in coordinate frame B.
 *
 *             The following coordinate frames are used:
 *
 *             VIO FRAME: Centered wherever the IMU was when VIO started and
 *             aligned with wherever the IMU was VIO started. This is NOT
 *             aligned with gravity and the user must make use of the provided
 *             gravity vector if they wish to align the VIO data to gravity.
 *
 *             IMU FRAME: Centered about IMU and aligned with the VOXL “common”
 *             IMU coordinate frame, NOT to the imu frame from any one specific
 *             chip since VOXL has multiple imus. T_imu_wrt_VIO and R_imu_to_vio
 *             describe the position and rotation of the IMU frame with respect
 *             to VIO frame. For a diagram explaining the VOXL “common” imu
 *             frame see https://docs.modalai.com/camera-imu-coordinate-frames/
 *
 *             CAMERA FRAME: Standard open-cv camera frame with X right, Y down,
 *             and Z out the lens. This relation is initially read from a config
 *             file but is optimized further in real time by the VIO algorithm
 *             allowing the user to make use of better estimation of the camera
 *             mounting angle to compensate for manufacturing tolerances.
 *
 *             VIO GRAVITY ALIGNED FRAME: Centered wherever VIO started with yaw
 *             aligned to IMU but roll/pitch aligned with gravity. VIO FRAME
 *             does not align with Z along gravity but with wherever the IMU was
 *             on initialization. If you application requires alignment with
 *             gravity then you can follow the example here:
 *             https://gitlab.com/voxl-public/voxl-vision-px4/-/blob/78feacef924ce64e4e1c4c3f3a8ae14d1b38630b/src/geometry.c#L321
 */

#ifndef MODAL_VIO_SERVER_INTERFACE_H
#define MODAL_VIO_SERVER_INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/**
 * The overall status of the VIO algorithm is described with three different
 * fields. The primary ‘state’ field is used to check the overall state of the
 * algorithm. The ‘state’ field can be VIO_STATE_FAILED, VIO_STATE_INITIALIZING,
 * or VIO_STATE_OK.
 *
 * When ‘state’ reports VIO_STATE_FAILED, the error_code field is set. Similarly
 * to posix errno, the ‘error_code’ contains the last thrown internal error. If
 * state==VIO_STATE_OK then the value contained in ‘error_code’ is undefined and
 * can be ignored.
 *
 * While the algorithm is running normally and state==VIO_STATE_OK then the user
 * can monitor the overall quality of the position estimate with the ‘quality’
 * field. This is a unitless measure of the VIO quality that is always positive
 * and increases with more accurate pose estimates. This is mostly derived from
 * the covariance matrix but also takes into account the number of features
 * being tracked and uncertainties in the algorithm’s behavior while
 * initializing.
 */
#define VIO_STATE_FAILED            0
#define VIO_STATE_INITIALIZING      1
#define VIO_STATE_OK                2

// codes 0-15 match mvVISLAM codes, don't change those!!
#define ERROR_CODE_COVARIANCE       (1<<0)  // Reset: cov not pos definite
#define ERROR_CODE_IMU_OOB          (1<<1)  // Reset: IMU exceeded range (out of bounds)
#define ERROR_CODE_IMU_BW           (1<<2)  // Reset: IMU bandwidth too low
#define ERROR_CODE_NOT_STATIONARY   (1<<3)  // Reset: not stationary at initialization
#define ERROR_CODE_NO_FEATURES      (1<<4)  // Reset: no features for x seconds
#define ERROR_CODE_CONSTRAINT       (1<<5)  // Reset: insufficient constraints from features
#define ERROR_CODE_FEATURE_ADD      (1<<6)  // Reset: failed to add new features
#define ERROR_CODE_VEL_INST_CERT    (1<<7)  // Reset: exceeded instant velocity uncertainty
#define ERROR_CODE_VEL_WINDOW_CERT  (1<<8)  // Reset: exceeded velocity uncertainty
#define ERROR_CODE_DROPPED_IMU      (1<<10) // Dropped IMU samples
#define ERROR_CODE_BAD_CAM_CAL      (1<<11) // Intrinsic camera cal questionable
#define ERROR_CODE_LOW_FEATURES     (1<<12) // Insufficient good features to initialize
#define ERROR_CODE_DROPPED_CAM      (1<<13) // Dropped camera frame
#define ERROR_CODE_DROPPED_GPS_VEL  (1<<14) // Dropped GPS velocity sample
#define ERROR_CODE_BAD_TIMESTAMP    (1<<15) // Sensor measurements with bad time stamps
#define ERROR_CODE_IMU_MISSING      (1<<16) // Missing IMU data
#define ERROR_CODE_CAM_MISSING      (1<<17) // Missing camera frames
#define ERROR_CODE_CAM_BAD_RES      (1<<18) // camera resolution unsupported
#define ERROR_CODE_CAM_BAD_FORMAT   (1<<19) // camera format unsupported
#define ERROR_CODE_UNKNOWN          (1<<20) // Unknwon error

/**
 * The following commands can be sent to the VIO server over its control pipe.
 * Commanding a reset will force the algorithm to reinitialize. This will take
 * an indeterminant amount of time and may require the IMU to detect a
 * stationary position before the reset completes if the server is configured to
 * only initialize when stationary. A hard reset will go back to reporting a
 * position of 0,0,0 after reinitializing. A soft reset will try to continue
 * reporting the last estiamted position after reset.
 *
 * More commands may be added to expand functionality in the future
 */
#define RESET_VIO_SOFT "reset_vio_soft"
#define RESET_VIO_HARD "reset_vio_hard"


/**
 * Unique 32-bit number used to signal the beginning of a data packet while
 * parsing a data stream. If this were to be cast as a float it would have a
 * value of 5.7x10^13 which is an impossible value for translations/rotation
 * readings making it unique as an identifier.
 *
 * Also it spells "VOXL" in ASCII
 */
#define VIO_MAGIC_NUMBER (0x564F584C)


/**
 * This is the data structure that vio servers should make available to clients
 * on the data pipe.
 *
 * totals 156 bytes
 */
typedef struct vio_data_t{
	uint32_t magic_number;      ///< Unique 32-bit number used to signal the beginning of a VIO packet while parsing a data stream.
	float quality;              ///< Quality is be >0 in normal use with a larger number indicating higher quality. A positive quality does not guarantee the algorithm has initialized completely.
	int64_t timestamp_ns;       ///< Timestamp in clock_monotonic system time of the provided pose.
	float T_imu_wrt_vio[3];     ///< Translation of the IMU with respect to VIO frame in meters.
	float R_imu_to_vio[3][3];   ///< Rotation matrix from IMU to VIO frame.
	float vel_imu_wrt_vio[3];   ///< Velocity of the imu with respect to the VIO frame.
	float imu_angular_vel[3];   ///< Angular velocity of the IMU about its X Y and Z axes respectively. Essentially filtered gyro values with internal biases applied.
	float gravity_vector[3];    ///< Estimation of the current gravity vector in VIO frame. Use this to estimate the rotation between VIO frame and a gravity-aligned VIO frame if desired.
	float T_cam_wrt_imu[3];     ///< Location of the optical center of the camera with respect to the IMU.
	float R_cam_to_imu[3][3];   ///< Rotation matrix from camera frame to IMU frame.
	uint32_t error_code;        ///< bitmask that can indicate multiple errors. may still contain errors if state==VIO_STATE_OK
	uint16_t n_feature_points;  ///< Number of optical feature points currently being tracked.
	uint8_t state;              ///< This is used to check the overall state of the algorithm. Can be VIO_STATE_FAILED, VIO_STATE_INITIALIZING, or VIO_STATE_OK.
	uint8_t reserved;           ///< extra byte reserved for future use
} __attribute__((packed)) vio_data_t;


/**
 * You don't have to use this read buffer size, but it is HIGHLY recommended to
 * use a multiple of the packet size so that you never read a partial packet
 * which would throw the reader out of sync. Here we use 26 packets which is
 * perhaps more than necessary but only takes a little under 1 page of memory
 * which is minimal.
 *
 * Note this is NOT the size of the pipe which can hold much more. This is just
 * the read buffer size allocated on the heap into which data from the pipe is
 * read.
 */
#define VIO_RECOMMENDED_READ_BUF_SIZE	(sizeof(vio_data_t) * 26)


/**
 * We recommend VIO servers use a 64k pipe size. This means every client would
 * get their own buffer of 14 seconds of VIO data at 30hz. Clients can
 * increase this buffer if they wish. voxl-qvio-server uses this as its default.
 * 64K is also the Linux Kernel default pipe size.
 */
#define VIO_RECOMMENDED_PIPE_SIZE	(64 * 1024)



/**
 * @brief      Use this to simultaneously validate that the bytes from a pipe
 *             contains valid data, find the number of valid packets
 *             contained in a single read from the pipe, and cast the raw data
 *             buffer as a vio_data_t* for easy access.
 *
 *             This does NOT copy any data and the user does not need to
 *             allocate a vio_data_t array separate from the pipe read buffer.
 *             The data can be read straight out of the pipe read buffer, much
 *             like reading data directly out of a mavlink_message_t message.
 *
 *             However, this does mean the user should finish processing this
 *             data before returning the pipe data callback which triggers a new
 *             read() of the data pipe.
 *
 * @param[in]  data       pointer to pipe read data buffer
 * @param[in]  bytes      number of bytes read into that buffer
 * @param[out] n_packets  number of valid packets received
 *
 * @return     Returns the same data pointer provided by the first argument, but
 *             cast to an vio_data_t* struct for convenience. If there was an
 *             error then NULL is returned and n_packets is set to 0
 */
static inline vio_data_t* modal_vio_validate_pipe_data(char* data, int bytes, int* n_packets)
{
	// cast raw data from buffer to an vio_data_t array so we can read data
	// without memcpy. Also write out packets read as 0 until we validate data.
	vio_data_t* new_ptr = (vio_data_t*) data;
	*n_packets = 0;

	// basic sanity checks
	if(bytes<0){
		fprintf(stderr, "ERROR validating VIO data received through pipe: number of bytes = %d\n", bytes);
		return NULL;
	}
	if(data==NULL){
		fprintf(stderr, "ERROR validating VIO data received through pipe: got NULL data pointer\n");
		return NULL;
	}
	if(bytes%sizeof(vio_data_t)){
		fprintf(stderr, "ERROR validating VIO data received through pipe: read partial packet\n");
		fprintf(stderr, "read %d bytes, but it should be a multiple of %d\n", bytes, sizeof(vio_data_t));
		return NULL;
	}

	// calculate number of packets locally until we validate each packet
	int n_packets_tmp = bytes/sizeof(vio_data_t);

	// check if any packets failed the magic number check
	int i, n_failed = 0;
	for(i=0;i<n_packets_tmp;i++){
		if(new_ptr[i].magic_number != VIO_MAGIC_NUMBER) n_failed++;
	}
	if(n_failed>0){
		fprintf(stderr, "ERROR validating VIO data received through pipe: %d of %d packets failed\n", n_failed, n_packets_tmp);
		return NULL;
	}

	// if we get here, all good. Write out the number of packets read and return
	// the new cast pointer. It's the same pointer the user provided but cast to
	// the right type for simplicity and easy of use.
	*n_packets = n_packets_tmp;
	return new_ptr;
}


static inline void modal_vio_print_state(int s)
{
	if     (s == VIO_STATE_FAILED)          printf("FAIL");
	else if(s == VIO_STATE_INITIALIZING)    printf("INIT");
	else if(s == VIO_STATE_OK)              printf("OKAY");
	else printf("UNKNOWN_VIO_STATE");
	return;
}

static inline void modal_vio_print_error_code(int e)
{
	if(e & ERROR_CODE_COVARIANCE)     printf(" COV_ERROR");
	if(e & ERROR_CODE_IMU_OOB)        printf(" IMU_OOB");
	if(e & ERROR_CODE_IMU_BW)         printf(" IMU_BW");
	if(e & ERROR_CODE_NOT_STATIONARY) printf(" NOT_STATIONARY");
	if(e & ERROR_CODE_NO_FEATURES)    printf(" NO_FEATURES");
	if(e & ERROR_CODE_CONSTRAINT)     printf(" CONSTRAINT_ERROR");
	if(e & ERROR_CODE_FEATURE_ADD)    printf(" FEATURE_ADD_ERROR");
	if(e & ERROR_CODE_VEL_INST_CERT)  printf(" VEL_INST_CERT");
	if(e & ERROR_CODE_VEL_WINDOW_CERT)printf(" VEL_WINDOW_CERT");
	if(e & ERROR_CODE_DROPPED_IMU)    printf(" DROPPED_IMU");
	if(e & ERROR_CODE_BAD_CAM_CAL)    printf(" BAD_CAM_CAL");
	if(e & ERROR_CODE_LOW_FEATURES)   printf(" LOW_FEATURES");
	if(e & ERROR_CODE_DROPPED_CAM)    printf(" DROPPED_CAM");
	if(e & ERROR_CODE_DROPPED_GPS_VEL)printf(" DROPPED_GPS_VEL");
	if(e & ERROR_CODE_BAD_TIMESTAMP)  printf(" BAD_TIMESTAMP");
	if(e & ERROR_CODE_UNKNOWN)        printf(" UNKNOWN_ERROR");
	if(e & ERROR_CODE_IMU_MISSING)    printf(" IMU_MISSING");
	if(e & ERROR_CODE_CAM_MISSING)    printf(" CAM_MISSING");
	if(e & ERROR_CODE_CAM_BAD_RES)    printf(" CAM_BAD_RES");
	if(e & ERROR_CODE_CAM_BAD_FORMAT) printf(" CAM_BAD_FORMAT");
	return;
}


#ifdef __cplusplus
}
#endif

#endif // MODAL_VIO_SERVER_INTERFACE_H
