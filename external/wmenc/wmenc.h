/*
 * neutron-wmenc: the Windows Media encoders behind wmvcore's writer (Windows Media Video V7 and V8, Windows Media
 * Audio 9.2). Six calls, plain C, fixed-size types, so that where the encoder lives can change without touching Wine.
 *
 * The same file is in Wine's dlls/wmvcore/ (the caller) and in neutron-wine's external/wmenc/ (the library).
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 */

#ifndef __NEUTRON_WMENC_H
#define __NEUTRON_WMENC_H

#include <stdint.h>

#define NWMENC_ABI 1

enum nwmenc_codec
{
    NWMENC_WMV1 = 1,    /* Windows Media Video V7, FOURCC WMV1 */
    NWMENC_WMV2 = 2,    /* Windows Media Video V8, FOURCC WMV2 */
    NWMENC_WMA2 = 3,    /* Windows Media Audio 9.2 (constant bit rate, format tag 0x161) */
};

enum nwmenc_status
{
    NWMENC_OK = 0,
    NWMENC_NEED_INPUT = 1,      /* pull: nothing ready */
    NWMENC_ERROR = -1,          /* the encoder refused the settings or the data */
    NWMENC_BUFFER = -2,         /* pull: the buffer is too small, *size says how much is needed */
};

struct nwmenc_config
{
    uint32_t abi;               /* NWMENC_ABI */
    uint32_t codec;
    uint32_t bitrate;           /* bits per second */
    uint32_t buffer_ms;         /* video: rate control window, 0 = the encoder's default */
    uint32_t width, height;
    int64_t frame_time;         /* video: 100 ns units per frame */
    uint32_t key_interval;      /* video: frames between key frames at most */
    uint32_t channels, rate;    /* audio */
    uint32_t reserved;          /* the same size on 32-bit and 64-bit */
};

struct nwmenc_format
{
    uint32_t extradata_size;
    uint8_t extradata[64];
    uint32_t block_align;       /* audio: bytes per packet */
    uint32_t frame_samples;     /* audio: samples per packet */
    uint32_t delay_samples;     /* audio: samples of silence the decoder puts out before the first input sample */
};

/* Video input: one I420 frame, rows packed (width, then (width + 1) / 2 twice). Audio input: interleaved
 * 16-bit samples, never past the end of the current encoder frame (frame_samples). Times are in 100 ns units and come back in the order they went in. */
#ifdef NWMENC_BUILD
#define NWMENC_API __attribute__((visibility("default")))
#else
#define NWMENC_API
#endif

struct nwmenc;
NWMENC_API int nwmenc_create(const struct nwmenc_config *config, struct nwmenc **out);
NWMENC_API int nwmenc_push(struct nwmenc *enc, const uint8_t *data, uint32_t size, int64_t time);
NWMENC_API int nwmenc_pull(struct nwmenc *enc, uint8_t *data, uint32_t *size, int64_t *time, uint32_t *key_frame);
NWMENC_API int nwmenc_get_format(struct nwmenc *enc, struct nwmenc_format *format);
NWMENC_API int nwmenc_drain(struct nwmenc *enc);
NWMENC_API void nwmenc_destroy(struct nwmenc *enc);

#endif
