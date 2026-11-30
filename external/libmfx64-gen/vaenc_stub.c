/*
 * vaenc_stub.c - TEST ONLY: a fake VA-API backend for libmfx64-gen (-Dtest_stub=true). Never ship a DLL built
 * with it. It pretends an Intel GPU encodes H.264 and HEVC and returns, per frame, a fake access unit whose
 * payload is text: the frame number, the frame type and byte sums of the luma and chroma planes it was given, so
 * a test can prove that the oneVPL front hands over the right planes, order and parameters. No GPU, no libva.
 *
 * Copyright 2026 the Neutron project. LGPL-2.1-or-later.
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vkenc_backend.h"

const char vaenc_stub_marker[] = "TEST-ONLY libmfx64-gen stub backend: never ship";

struct vaenc
{
    vkenc_params params;
    pthread_mutex_t lock;
    unsigned int submitted, received, bps;
    struct { uint8_t *data; size_t size; int idr; } queue[4];
    uint8_t headers[64];
    size_t headers_size;
};

int vaenc_probe(vkenc_codec codec, struct enc_probe *probe)
{
    memset(probe, 0, sizeof(*probe));
    probe->caps.available = 1;
    probe->caps.vendor_id = 0x8086;
    probe->caps.device_id = 0xa780;
    snprintf(probe->caps.device_name, sizeof(probe->caps.device_name), "TEST STUB (no GPU)");
    probe->caps.min_width = probe->caps.min_height = 16;
    probe->caps.max_width = probe->caps.max_height = 8192;
    probe->caps.max_bitrate = 800000000;
    probe->caps.supports_10bit = codec == VKENC_CODEC_HEVC;
    probe->caps.supports_cbr = probe->caps.supports_vbr = probe->caps.supports_icq = probe->caps.supports_cqp = 1;
    return 0;
}

int vaenc_create(const vkenc_params *params, struct vaenc **out, char *err, size_t errlen)
{
    static const uint8_t h264[] = {0,0,0,1,0x67,100,0,41,0xaa, 0,0,0,1,0x68,0xbb};
    static const uint8_t hevc[] = {0,0,0,1,0x40,1,0xcc, 0,0,0,1,0x42,1,0xdd, 0,0,0,1,0x44,1,0xee};
    struct vaenc *enc = calloc(1, sizeof(*enc));

    if (!enc) return -1;
    enc->params = *params;
    enc->bps = params->format == VKENC_FMT_P010 ? 2 : 1;
    pthread_mutex_init(&enc->lock, NULL);
    if (params->codec == VKENC_CODEC_HEVC) memcpy(enc->headers, hevc, enc->headers_size = sizeof(hevc));
    else memcpy(enc->headers, h264, enc->headers_size = sizeof(h264));
    fprintf(stderr, "vaenc-stub: create codec %d fmt %d %ux%u fps %u/%u rc %d target %llu peak %llu quality %u idr %u "
            "profile %d level %d tier %d vui %d/%d/%d range %d\n", params->codec, params->format, params->width,
            params->height, params->fps_num, params->fps_den, params->rc, (unsigned long long)params->target_bitrate,
            (unsigned long long)params->peak_bitrate, params->quality, params->idr_period, params->profile,
            params->level, params->tier, params->color_primaries, params->transfer_characteristics,
            params->matrix_coefficients, params->full_range);
    *out = enc;
    return 0;
}

int vaenc_submit(struct vaenc *enc, const uint8_t *data, uint32_t pitch, int force_idr)
{
    unsigned int w = enc->params.width * enc->bps, h = enc->params.height, i, j, slot;
    unsigned int period = enc->params.idr_period ? enc->params.idr_period : 60;
    uint32_t ysum = 0, csum = 0;
    char text[160];
    int idr, n;

    pthread_mutex_lock(&enc->lock);
    if (enc->submitted - enc->received >= 4)
    {
        pthread_mutex_unlock(&enc->lock);
        return 1;
    }
    for (i = 0; i < h; i++) for (j = 0; j < w; j++) ysum += data[(size_t)i * pitch + j];
    for (i = 0; i < (h + 1) / 2; i++) for (j = 0; j < w; j++) csum += data[(size_t)(h + i) * pitch + j];
    idr = force_idr || !(enc->submitted % period);
    slot = enc->submitted % 4;
    n = snprintf(text, sizeof(text), "frame=%u type=%s ysum=%08x csum=%08x;", enc->submitted, idr ? "IDR" : "P",
                 ysum, csum);
    enc->queue[slot].data = malloc(enc->headers_size + 5 + n);
    enc->queue[slot].size = 0;
    if (idr)
    {
        memcpy(enc->queue[slot].data, enc->headers, enc->headers_size);
        enc->queue[slot].size = enc->headers_size;
    }
    memcpy(enc->queue[slot].data + enc->queue[slot].size, "\0\0\0\1", 4);
    enc->queue[slot].data[enc->queue[slot].size + 4] = enc->params.codec == VKENC_CODEC_HEVC ? (idr ? 0x26 : 0x02)
                                                                                           : (idr ? 0x65 : 0x41);
    memcpy(enc->queue[slot].data + enc->queue[slot].size + 5, text, n);
    enc->queue[slot].size += 5 + n;
    enc->queue[slot].idr = idr;
    enc->submitted++;
    pthread_mutex_unlock(&enc->lock);
    return 0;
}

int vaenc_receive(struct vaenc *enc, uint8_t **buf, size_t *len, int *is_idr)
{
    unsigned int slot;

    pthread_mutex_lock(&enc->lock);
    if (enc->received == enc->submitted)
    {
        pthread_mutex_unlock(&enc->lock);
        return 0;
    }
    slot = enc->received++ % 4;
    *buf = enc->queue[slot].data;
    *len = enc->queue[slot].size;
    *is_idr = enc->queue[slot].idr;
    enc->queue[slot].data = NULL;
    pthread_mutex_unlock(&enc->lock);
    return 1;
}

int vaenc_drain(struct vaenc *enc)
{
    return 0;
}

int vaenc_sequence_header(struct vaenc *enc, const uint8_t **buf, size_t *len)
{
    *buf = enc->headers;
    *len = enc->headers_size;
    return 0;
}

void vaenc_destroy(struct vaenc *enc)
{
    unsigned int i;
    if (!enc) return;
    for (i = 0; i < 4; i++) free(enc->queue[i].data);
    pthread_mutex_destroy(&enc->lock);
    free(enc);
}
