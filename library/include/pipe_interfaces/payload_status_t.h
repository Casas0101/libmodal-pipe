#ifndef PAYLOAD_STATUS_T_H
#define PAYLOAD_STATUS_T_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

////////////////////////////////////////////////////////////////////////////////
// PAYLOAD STATUS
////////////////////////////////////////////////////////////////////////////////

/**
 * @brief      Common interface for Payload Status
 *
 *             Applications that show payload status can use this interface
 */

/**
 * Unique 32-bit number used to signal the beginning of a data packet while
 * parsing a data stream.
 *
 */
#include "magic_number.h"
#ifndef PAYLOAD_STATUS_MAGIC_NUMBER
#error "PAYLOAD_STATUS_MAGIC_NUMBER not defined!"
#endif

/**
 * This is the data structure that holds the payload status data.
 */
typedef struct payload_status_t
{
    uint32_t magic_number;     ///< Unique 32-bit number used to signal the beginning of a payload_status packet.
    uint64_t timestamp_ns;     ///< [ns] Timestamp in ns
    uint32_t type;             ///< Payload type and flags
    char status[64];           ///< Status string (null-terminated, max 32 chars + null terminator + padding for future)
    uint8_t state;             ///< State byte: bit 0 = actuator_ok, bit 1 = arm state, bit 2 = trig state
    uint8_t padding[3];        ///< Future use

} __attribute__((packed)) payload_status_t;


/**
 * You don't have to use this read buffer size, but it is HIGHLY recommended to
 * use a multiple of the packet size so that you never read a partial packet
 * which would throw the reader out of sync.
 *
 * Note this is NOT the size of the pipe which can hold more. This is just the
 * read buffer size allocated on the heap into which data from the pipe is read.
 */
#define PAYLOAD_STATUS_RECOMMENDED_READ_BUF_SIZE (sizeof(payload_status_t) * 32)

/**
 * 64KB is the Linux default pipe size, which should be more than enough since
 * payload status messages do not come out at a very high rate.
 */
#define PAYLOAD_STATUS_RECOMMENDED_PIPE_SIZE (64 * 1024)

#ifdef __cplusplus
}
#endif

#endif