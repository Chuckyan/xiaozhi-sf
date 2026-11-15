/*
 * Copyright (c) 2026
 * SPDX-License-Identifier: Apache-2.0
 *
 * 64-bit integer-phase audio resampler to prevent IEEE-754 float32 precision
 * collapse during long playback sessions (matching SiFli-SDK commit 370fe417).
 */

#include <rtthread.h>
#include <string.h>
#include "xz_resample.h"

extern void *opus_heap_malloc(uint32_t size);
extern void opus_heap_free(void *p);

static inline int16_t xz_lerp_int16(int16_t a, int16_t b, uint32_t rem, uint32_t denom)
{
    int32_t diff = (int32_t)b - (int32_t)a;
    return (int16_t)((int32_t)a + (int32_t)(((int64_t)diff * (int64_t)rem) / (int32_t)denom));
}

xz_resample_t *xz_resample_open(uint8_t channels, uint32_t src_samplerate, uint32_t dst_samplerate)
{
    if ((channels != 1 && channels != 2) || src_samplerate == 0 || dst_samplerate == 0)
    {
        return NULL;
    }

    xz_resample_t *p = (xz_resample_t *)opus_heap_malloc(sizeof(xz_resample_t));
    if (!p)
    {
        return NULL;
    }

    memset(p, 0, sizeof(xz_resample_t));
    p->channels = channels;
    p->src_samplerate = src_samplerate;
    p->dst_samplerate = dst_samplerate;
    p->ratio = (float)dst_samplerate / (float)src_samplerate;
    /* Pre-size for up to a 60ms @ 24kHz frame (1440 samples) plus safety headroom */
    p->dst_size = (uint32_t)(((uint64_t)1440 * dst_samplerate) / src_samplerate)
                  * (uint32_t)sizeof(int16_t) * channels + 100;
    p->dst = (int16_t *)opus_heap_malloc(p->dst_size);
    if (!p->dst)
    {
        opus_heap_free(p);
        return NULL;
    }

    return p;
}

int16_t *xz_resample_get_output(xz_resample_t *p)
{
    return p ? p->dst : NULL;
}

void xz_resample_reset(xz_resample_t *p)
{
    if (!p)
    {
        return;
    }

    p->dst_bytes = 0;
    p->total_src_index = 0;
    p->next_src_index = 0;
    p->src_phase_remainder = 0;
    p->last_left = 0;
    p->last_right = 0;
}

void xz_resample_close(xz_resample_t *p)
{
    if (!p)
    {
        return;
    }

    if (p->dst)
    {
        opus_heap_free(p->dst);
    }
    opus_heap_free(p);
}

uint32_t xz_resample_process(xz_resample_t *p, const int16_t *src, uint32_t src_bytes, uint8_t is_last_packet)
{
    if (!p || !src || src_bytes == 0)
    {
        if (p)
        {
            p->dst_bytes = 0;
        }
        return 0;
    }

    uint32_t new_size = (uint32_t)(((uint64_t)src_bytes * p->dst_samplerate) / p->src_samplerate) + 100;
    if (new_size > p->dst_size)
    {
        int16_t *new_dst = (int16_t *)opus_heap_malloc(new_size);
        RT_ASSERT(new_dst);
        opus_heap_free(p->dst);
        p->dst = new_dst;
        p->dst_size = new_size;
    }

    if (p->src_samplerate == p->dst_samplerate)
    {
        memcpy(p->dst, src, src_bytes);
        p->dst_bytes = src_bytes;
        return src_bytes;
    }

    uint32_t samples = src_bytes / (uint32_t)sizeof(int16_t) / p->channels;
    if (samples == 0)
    {
        p->dst_bytes = 0;
        return 0;
    }

    int16_t *dst = p->dst;
    uint32_t current = 0;
    uint32_t src_step = p->src_samplerate / p->dst_samplerate;
    uint32_t src_step_remainder = p->src_samplerate % p->dst_samplerate;

    while (1)
    {
        int64_t src_index;
        if (p->next_src_index >= p->total_src_index)
        {
            src_index = (int64_t)(p->next_src_index - p->total_src_index);
        }
        else
        {
            src_index = -(int64_t)(p->total_src_index - p->next_src_index);
        }

        if (src_index + 1 >= (int64_t)samples)
        {
            if (p->channels == 1)
            {
                p->last_left = src[samples - 1];
            }
            else
            {
                p->last_left = src[2 * samples - 2];
                p->last_right = src[2 * samples - 1];
            }
            p->total_src_index += samples;
            break;
        }

        RT_ASSERT((uint64_t)(current + 1) * sizeof(int16_t) * p->channels <= p->dst_size);

        if (src_index < 0)
        {
            if (p->channels == 1)
            {
                *dst++ = xz_lerp_int16(p->last_left, src[0], p->src_phase_remainder, p->dst_samplerate);
            }
            else
            {
                *dst++ = xz_lerp_int16(p->last_left, src[0], p->src_phase_remainder, p->dst_samplerate);
                *dst++ = xz_lerp_int16(p->last_right, src[1], p->src_phase_remainder, p->dst_samplerate);
            }
        }
        else
        {
            uint32_t idx = (uint32_t)src_index;
            if (p->channels == 1)
            {
                *dst++ = xz_lerp_int16(src[idx], src[idx + 1], p->src_phase_remainder, p->dst_samplerate);
            }
            else
            {
                *dst++ = xz_lerp_int16(src[idx * 2], src[idx * 2 + 2], p->src_phase_remainder, p->dst_samplerate);
                *dst++ = xz_lerp_int16(src[idx * 2 + 1], src[idx * 2 + 3], p->src_phase_remainder, p->dst_samplerate);
            }
        }

        current++;

        if (p->src_phase_remainder >= p->dst_samplerate - src_step_remainder)
        {
            p->src_phase_remainder -= p->dst_samplerate - src_step_remainder;
            p->next_src_index += src_step + 1;
        }
        else
        {
            p->src_phase_remainder += src_step_remainder;
            p->next_src_index += src_step;
        }
    }

    if (is_last_packet)
    {
        RT_ASSERT((uint64_t)(current + 1) * sizeof(int16_t) * p->channels <= p->dst_size);
        if (p->channels == 1)
        {
            *dst++ = src[samples - 1];
        }
        else
        {
            *dst++ = src[2 * samples - 2];
            *dst++ = src[2 * samples - 1];
        }
        current++;
    }

    p->dst_bytes = current * (uint32_t)sizeof(int16_t) * p->channels;
    return p->dst_bytes;
}
