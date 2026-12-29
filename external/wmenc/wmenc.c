/*
 * libneutron-wmenc.so: Windows Media Video V7 / V8 and Windows Media Audio 9.2 encoders for wmvcore's writer.
 * A thin layer over a private FFmpeg libavcodec (only the wmv1, wmv2 and wmav2 encoders, LGPL configuration), linked
 * statically with every FFmpeg symbol hidden: it neither uses nor clashes with the libavcodec of the host or of a program.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#define NWMENC_BUILD
#include "wmenc.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "libavcodec/avcodec.h"
#include "libavutil/channel_layout.h"
#include "libavutil/opt.h"

static const char build_id[] __attribute__((used)) = NWMENC_BUILD_ID;

/* build.sh: FFmpeg's sinh() and cosh() come here (ld --wrap), see there. */
double __wrap_sinh(double x) { return (exp(x) - exp(-x)) / 2; }
double __wrap_cosh(double x) { return (exp(x) + exp(-x)) / 2; }

struct nwmenc
{
    AVCodecContext *ctx;
    AVFrame *frame;
    AVPacket *packet;
    int have_packet, video;
    /* video: input times by frame index */
    int64_t frames, *times;
    unsigned int times_size;
    /* audio */
    int16_t *pcm;               /* one encoder frame, interleaved */
    uint32_t pcm_fill, channels;
    int64_t samples, base_time;
    int have_base;
};

void nwmenc_destroy(struct nwmenc *enc)
{
    if (!enc)
        return;
    avcodec_free_context(&enc->ctx);
    av_frame_free(&enc->frame);
    av_packet_free(&enc->packet);
    free(enc->times);
    free(enc->pcm);
    free(enc);
}

int nwmenc_create(const struct nwmenc_config *config, struct nwmenc **out)
{
    static const enum AVCodecID ids[] = {0, AV_CODEC_ID_WMV1, AV_CODEC_ID_WMV2, AV_CODEC_ID_WMAV2};
    const AVCodec *codec;
    AVCodecContext *ctx;
    struct nwmenc *enc;

    *out = NULL;
    if (config->abi != NWMENC_ABI || config->codec < NWMENC_WMV1 || config->codec > NWMENC_WMA2)
        return NWMENC_ERROR;
    av_log_set_level(AV_LOG_QUIET);
    if (!(codec = avcodec_find_encoder(ids[config->codec])) || !(enc = calloc(1, sizeof(*enc))))
        return NWMENC_ERROR;
    if (!(enc->ctx = ctx = avcodec_alloc_context3(codec)) || !(enc->frame = av_frame_alloc())
            || !(enc->packet = av_packet_alloc()))
        goto fail;

    ctx->bit_rate = config->bitrate;
    ctx->thread_count = 1;
    if (config->codec != NWMENC_WMA2)
    {
        enc->video = 1;
        if (!config->width || !config->height || config->frame_time <= 0)
            goto fail;
        ctx->width = config->width;
        ctx->height = config->height;
        ctx->pix_fmt = AV_PIX_FMT_YUV420P;
        ctx->max_b_frames = 0;
        ctx->gop_size = config->key_interval ? config->key_interval : 1;
        /* Frame count time base: neither bitstream carries times, the container does. */
        av_reduce(&ctx->time_base.num, &ctx->time_base.den, config->frame_time, 10000000, 60000);
        ctx->framerate = av_inv_q(ctx->time_base);
        if (config->buffer_ms)
        {
            int64_t bits = (int64_t)config->bitrate * config->buffer_ms / 1000;
            ctx->bit_rate_tolerance = FFMIN(FFMAX(bits, ctx->bit_rate / 25), INT32_MAX);
        }
        enc->frame->format = ctx->pix_fmt;
        enc->frame->width = ctx->width;
        enc->frame->height = ctx->height;
    }
    else
    {
        if (config->channels < 1 || config->channels > 2 || !config->rate)
            goto fail;
        enc->channels = config->channels;
        ctx->sample_rate = config->rate;
        ctx->sample_fmt = AV_SAMPLE_FMT_FLTP;
        ctx->time_base = (AVRational){1, config->rate};
        av_channel_layout_default(&ctx->ch_layout, config->channels);
    }
    if (avcodec_open2(ctx, codec, NULL) < 0)
        goto fail;
    if (!enc->video)
    {
        enc->frame->format = ctx->sample_fmt;
        enc->frame->nb_samples = ctx->frame_size;
        enc->frame->sample_rate = ctx->sample_rate;
        if (av_channel_layout_copy(&enc->frame->ch_layout, &ctx->ch_layout) < 0
                || !(enc->pcm = malloc(ctx->frame_size * enc->channels * sizeof(*enc->pcm))))
            goto fail;
    }
    if (av_frame_get_buffer(enc->frame, 0) < 0)
        goto fail;
    *out = enc;
    return NWMENC_OK;

fail:
    nwmenc_destroy(enc);
    return NWMENC_ERROR;
}

static int push_audio_frame(struct nwmenc *enc)
{
    uint32_t i, c, count = enc->ctx->frame_size;
    int ret;

    if (av_frame_make_writable(enc->frame) < 0)
        return NWMENC_ERROR;
    memset(enc->pcm + enc->pcm_fill * enc->channels, 0,
            (count - enc->pcm_fill) * enc->channels * sizeof(*enc->pcm));
    for (c = 0; c < enc->channels; ++c)
    {
        float *dst = (float *)enc->frame->extended_data[c];
        for (i = 0; i < count; ++i)
            dst[i] = enc->pcm[i * enc->channels + c] / 32768.0f;
    }
    enc->pcm_fill = 0;
    enc->frame->pts = enc->samples;
    enc->samples += count;
    ret = avcodec_send_frame(enc->ctx, enc->frame);
    return ret < 0 ? NWMENC_ERROR : NWMENC_OK;
}

/* The caller pulls everything that is ready after each push. */
int nwmenc_push(struct nwmenc *enc, const uint8_t *data, uint32_t size, int64_t time)
{
    if (enc->video)
    {
        uint32_t w = enc->ctx->width, h = enc->ctx->height, cw = (w + 1) / 2, ch = (h + 1) / 2, plane, y;

        if (size < w * h + 2 * cw * ch || av_frame_make_writable(enc->frame) < 0)
            return NWMENC_ERROR;
        if (enc->frames >= enc->times_size)
        {
            unsigned int new_size = enc->times_size ? enc->times_size * 2 : 256;
            int64_t *times = realloc(enc->times, new_size * sizeof(*times));
            if (!times)
                return NWMENC_ERROR;
            enc->times = times;
            enc->times_size = new_size;
        }
        for (plane = 0; plane < 3; ++plane)
        {
            uint32_t pw = plane ? cw : w, ph = plane ? ch : h;
            for (y = 0; y < ph; ++y, data += pw)
                memcpy(enc->frame->data[plane] + y * enc->frame->linesize[plane], data, pw);
        }
        enc->times[enc->frames] = time;
        enc->frame->pts = enc->frames++;
        enc->frame->pict_type = AV_PICTURE_TYPE_NONE;
        return avcodec_send_frame(enc->ctx, enc->frame) < 0 ? NWMENC_ERROR : NWMENC_OK;
    }

    /* At most up to the end of the current encoder frame (frame_samples), so that one packet at most is pending. */
    size /= enc->channels * sizeof(*enc->pcm);
    if (size > enc->ctx->frame_size - enc->pcm_fill)
        return NWMENC_ERROR;
    if (!enc->have_base)
    {
        enc->base_time = time;
        enc->have_base = 1;
    }
    memcpy(enc->pcm + enc->pcm_fill * enc->channels, data, size * enc->channels * sizeof(*enc->pcm));
    enc->pcm_fill += size;
    return enc->pcm_fill == enc->ctx->frame_size ? push_audio_frame(enc) : NWMENC_OK;
}

int nwmenc_pull(struct nwmenc *enc, uint8_t *data, uint32_t *size, int64_t *time, uint32_t *key_frame)
{
    if (!enc->have_packet)
    {
        int ret = avcodec_receive_packet(enc->ctx, enc->packet);

        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            return NWMENC_NEED_INPUT;
        if (ret < 0)
            return NWMENC_ERROR;
        enc->have_packet = 1;
    }
    if (*size < enc->packet->size)
    {
        *size = enc->packet->size;
        return NWMENC_BUFFER;
    }
    memcpy(data, enc->packet->data, enc->packet->size);
    *size = enc->packet->size;
    if (enc->video)
    {
        int64_t pts = enc->packet->pts;
        *time = pts >= 0 && pts < enc->frames ? enc->times[pts] : 0;
        *key_frame = !!(enc->packet->flags & AV_PKT_FLAG_KEY);
    }
    else
    {
        /* The packet's time minus the encoder's delay: the first packet decodes to silence before the first sample. */
        *time = enc->base_time + av_rescale(enc->packet->pts, 10000000, enc->ctx->sample_rate);
        *key_frame = 1;
    }
    av_packet_unref(enc->packet);
    enc->have_packet = 0;
    return NWMENC_OK;
}

int nwmenc_get_format(struct nwmenc *enc, struct nwmenc_format *format)
{
    memset(format, 0, sizeof(*format));
    if (enc->ctx->extradata_size > (int)sizeof(format->extradata))
        return NWMENC_ERROR;
    format->extradata_size = enc->ctx->extradata_size;
    if (enc->ctx->extradata_size)
        memcpy(format->extradata, enc->ctx->extradata, enc->ctx->extradata_size);
    if (!enc->video)
    {
        format->block_align = enc->ctx->block_align;
        format->frame_samples = enc->ctx->frame_size;
        format->delay_samples = enc->ctx->initial_padding;
    }
    return NWMENC_OK;
}

/* After this only pull is allowed. The last audio samples need one more frame of silence to come out of the overlap. */
int nwmenc_drain(struct nwmenc *enc)
{
    if (!enc->video && enc->have_base && push_audio_frame(enc) < 0)
        return NWMENC_ERROR;
    return avcodec_send_frame(enc->ctx, NULL) < 0 ? NWMENC_ERROR : NWMENC_OK;
}
