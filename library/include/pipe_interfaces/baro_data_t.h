#ifndef BARO_DATA_T_H
#define BARO_DATA_T_H

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>
#include <modal_pipe_common.h>

////////////////////////////////////////////////////////////////////////////////
// BAROMETER
////////////////////////////////////////////////////////////////////////////////

/**
 * Unique 32-bit number used to signal the beginning of a data packet while
 * parsing a data stream. This magic number is the ASCII value for "BARO".
 *
 */
#define BARO_MAGIC_NUMBER (0x4241524F)

    /**
     * This is the data structure that holds the barometer data.
     */
    typedef struct baro_data_t
    {
        uint32_t magic_number; ///< Unique 32-bit number used to signal the beginning of a Baro packet.
        float pressure_pa;     ///< Pressure in Pascals
        float temperature_c;   ///< Temperature in Celsius
        int64_t timestamp_ns;  ///< Timestamp in nanoseconds
        uint32_t reserved_1;   ///< two reserved spots
        uint32_t reserved_2;
    } __attribute__((packed)) baro_data_t;


/**
 * You don't have to use this read buffer size, but it is HIGHLY recommended to
 * use a multiple of the packet size so that you never read a partial packet
 * which would throw the reader out of sync. Here we use 450 packets because the
 * baro_data packet is just 28 bytes long and this gives a buffer at 12k
 *
 * Note this is NOT the size of the pipe which can hold more. This is just the
 * read buffer size allocated on the heap into which data from the pipe is read.
 */
#define BARO_RECOMMENDED_READ_BUF_SIZE (sizeof(baro_data_t) * 450)

/**
 * We recommend baro servers use a pipe size of 64kB. This does not take up too much
 *  space while still allowing for 1170 packets.
 */
#define BARO_RECOMMENDED_PIPE_SIZE (32 * 1024)



#ifdef __cplusplus
}
#endif

#endif