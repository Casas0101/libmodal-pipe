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

#define LE_CAMERA
#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <assert.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <unordered_map>
#include <linux/dma-heap.h>

#include <hardware/camera3.h>
#include <hardware/linuxembeddedgralloc.h>
#include <camx/camxformatutilexternal.h>

#include "../buffers.h"


static int g_dev_fd;


static void* _get_uv_start_from_fmt(uint8_t* block_start, uint32_t aligned_width, uint32_t aligned_height,
        uint32_t fmt) {
    switch(fmt) {
        case HAL_PIXEL_FORMAT_YCBCR_420_888:
            return static_cast<void*>(block_start + (aligned_width * aligned_height));

        case HAL_PIXEL_FORMAT_BLOB:
        case HAL_PIXEL_FORMAT_RAW10:
        case HAL_PIXEL_FORMAT_RAW12:
            return nullptr;

        default:
            printf("Got unsupported format in %s, returning nullptr\n", __FUNCTION__);
            return nullptr;
    }
}


static const std::unordered_map<uint32_t, CamxPixelFormat> hal_to_camx_pix_fmt = {
    {HAL_PIXEL_FORMAT_YCBCR_420_888, CamxPixelFormat::CAMERA_PIXEL_FORMAT_MULTIPLANAR_FLEX}
};


static CamxPixelFormat _convert_hal_to_camx_pixel_format(uint32_t hal_format) {
    auto it = hal_to_camx_pix_fmt.find(hal_format);
    if (it != hal_to_camx_pix_fmt.end()) {
        return it->second;
    }
    
    printf("Received unrecognized hal3 format in %s\n", __func__);
    return static_cast<CamxPixelFormat>(0);
}


int init_buffer_allocator()
{
    g_dev_fd = open("/dev/dma_heap/qcom,system", O_RDONLY | O_CLOEXEC);
    assert(g_dev_fd >= 0);
    printf("Created DMA BUF device\n");

    return 0;
}


int shutdown_buffer_allocator()
{
    if (g_dev_fd >= 0){
        close(g_dev_fd);
    }

    return 0;
}


int allocate_one_buffer(mpa_ion_buf_t* buf, int width, int height, uint32_t hal3_format, uint32_t gralloc_flags)
{
    int stride = width;
    int scanline = width;
    unsigned int size = 1;
    int res;

    CamxPixelFormat cam_format = _convert_hal_to_camx_pixel_format(hal3_format);
    // printf("Mapped CamxPixelFormat: 0x%08X\n", cam_format);
    res = CamxFormatUtil_GetBufferSize(cam_format, width, height, &size);
    if (res != 0) {
        printf("%s: failed to get size for DMA buffer: %d\n", __func__, res);
        return -EINVAL;
    }
    // printf("Buffer Size: %u bytes\n", size);

    int plane_count;
    CamxPlaneType plane_types[CamxFormatUtilMaxNumPlanes] = {};
    res = CamxFormatUtil_GetPlaneTypes(cam_format, plane_types, &plane_count);
    if (res != 0) {
        printf("%s: failed to get plane types for format: %d\n", __func__, res);
        return -EINVAL;
    }
    // printf("Plane Count: %d\n", plane_count);
    // for (int i = 0; i < plane_count; ++i) {
    //     printf("  Plane %d Type: %d\n", i, plane_types[i]);
    // }

    res = CamxFormatUtil_GetStrideInBytes(cam_format, plane_types[0], width, &stride);
    if (res != 0) {
        printf("%s: failed to get stride for format: %d\n", __func__, res);
        return -EINVAL;
    }
    // printf("Stride (bytes): %d\n", stride);

    res = CamxFormatUtil_GetScanline(cam_format, plane_types[0], height, &scanline);
    if (res != 0) {
      printf("%s: failed to get scan line for format: %d\n", __func__, res);
      return -EINVAL;
    }
    // printf("Scanline (lines): %d\n", scanline);

    struct dma_heap_allocation_data alloc_data;
    alloc_data.fd = 0;
    alloc_data.len = (unsigned long)size;
    alloc_data.fd_flags = O_RDWR | O_CLOEXEC;
    alloc_data.heap_flags = 0;

    res = ioctl(g_dev_fd, DMA_HEAP_IOCTL_ALLOC, &alloc_data);
    if (0 != res) {
        printf("%s: Unable to allocate DMA buffer: %d\n", __func__, res);
        return -EINVAL;
    }

    void* buf_addr = mmap(0, size, PROT_READ | PROT_WRITE, MAP_SHARED, alloc_data.fd, 0);
    if (buf_addr == NULL) {
        int errsv = errno;
        printf("Unable to mmap buffer object: %s (errno=%d)\n", strerror(errsv), errsv);
        return -EINVAL;
    }

    buf->vaddress = buf_addr;
    buf->uvHead   = _get_uv_start_from_fmt((uint8_t*) buf_addr, stride, scanline, hal3_format);
    buf->size     = size;
    buf->width    = width;
    buf->height   = height;
    buf->stride   = stride;
    buf->slice    = scanline;
    buf->fd       = alloc_data.fd;

    private_handle_t *priv_handle = new private_handle_t(alloc_data.fd, size, (int)gralloc_flags, 0, hal3_format, width, height);
    priv_handle->width = stride;
    priv_handle->height = scanline;

    buf->handle   = static_cast<native_handle_t*>(priv_handle);

    return 0;
}


int delete_one_buffer(mpa_ion_buf_t* buf)
{
    // printf("Unmapping buffer: vaddr=%p, size=%zu bytes\n", buf->vaddress, buf->size);
    munmap(buf->vaddress, buf->size);
    close(buf->fd);
    delete buf->handle;

    return 0;
}
