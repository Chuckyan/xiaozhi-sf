#ifndef XZ_RESAMPLE_H
#define XZ_RESAMPLE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 64-bit integer-phase linear resampler state (ported from SiFli-SDK 370fe417)
 */
typedef struct
{
    float    ratio;
    int16_t *dst;
    uint32_t dst_size;
    uint32_t dst_bytes;
    uint64_t total_src_index;
    uint64_t next_src_index;
    uint32_t src_phase_remainder;
    uint32_t src_samplerate;
    uint32_t dst_samplerate;
    int16_t  last_left;
    int16_t  last_right;
    uint8_t  channels;
} xz_resample_t;

xz_resample_t *xz_resample_open(uint8_t channels, uint32_t src_samplerate, uint32_t dst_samplerate);
uint32_t xz_resample_process(xz_resample_t *p, const int16_t *src, uint32_t src_bytes, uint8_t is_last_packet);
int16_t *xz_resample_get_output(xz_resample_t *p);
void xz_resample_reset(xz_resample_t *p);
void xz_resample_close(xz_resample_t *p);

#ifdef __cplusplus
}
#endif

#endif /* XZ_RESAMPLE_H */
