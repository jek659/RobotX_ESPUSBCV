#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Nearest-neighbor resize, GRAY8 only. Source and destination must not overlap.
inline void resizeGray(const uint8_t* src, uint32_t sw, uint32_t sh, size_t stride,
                       uint8_t* dst, uint32_t dw, uint32_t dh) {
    if (!src || !dst || !sw || !sh || !dw || !dh) return;
    if (sw == dw && sh == dh && stride == dw) {
        memcpy(dst, src, size_t(dw) * dh);
        return;
    }
    for (uint32_t y = 0; y < dh; ++y) {
        const uint8_t* row = src + size_t(y * sh / dh) * stride;
        for (uint32_t x = 0; x < dw; ++x) {
            dst[size_t(y) * dw + x] = row[x * sw / dw];
        }
    }
}
