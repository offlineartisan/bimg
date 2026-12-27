/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef BIMG_RATTLE_H
#define BIMG_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Proved x86-64 Linux Rattle kernels for bkaradzic/bimg linear RGBA8 2x2 downsample.
 *
 * The caller must provide valid, disjoint slices. The wrapper checks dimensions, pitches and lengths.
 * - src_ptr and dst_ptr are non-NULL and non-aliasing (dst_ptr != src_ptr).
 * - 1 <= width <= 65536, 1 <= height <= 65536.
 * - width * 4 <= src_pitch <= 262144.
 * - max(1, width / 2) * 4 <= dst_pitch <= 262144.
 * - height * src_pitch <= src_len.
 * - max(1, height / 2) * dst_pitch <= dst_len.
 *
 * Returns 0 on success, -1 for invalid dimensions, pitches or lengths.
 */
int32_t bimg_rattle_rgba8_linear_downsample2x2_base(
    const uint8_t *src_ptr, size_t src_len,
    uint8_t *dst_ptr, size_t dst_len,
    size_t width, size_t height,
    size_t src_pitch, size_t dst_pitch);

int32_t bimg_rattle_rgba8_linear_downsample2x2_opt(
    const uint8_t *src_ptr, size_t src_len,
    uint8_t *dst_ptr, size_t dst_len,
    size_t width, size_t height,
    size_t src_pitch, size_t dst_pitch);

#ifdef __cplusplus
}
#endif

#endif /* BIMG_RATTLE_H */
