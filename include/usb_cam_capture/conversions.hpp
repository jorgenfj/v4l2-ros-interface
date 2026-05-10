#pragma once

#include <cstdint>

// Inline BT.601 colour-space conversions — no external dependencies.
// All functions expect src to be tightly packed YUYV (4 bytes per 2 pixels).

namespace usb_cam {

inline void yuyv_to_rgb8(const uint8_t * src, uint8_t * dst, int width, int height)
{
    auto clamp = [](int x) -> uint8_t {
        return static_cast<uint8_t>(x < 0 ? 0 : x > 255 ? 255 : x);
    };
    const int npairs = width * height / 2;
    for (int i = 0; i < npairs; ++i) {
        const int y0 = src[4 * i + 0];
        const int u  = src[4 * i + 1] - 128;
        const int y1 = src[4 * i + 2];
        const int v  = src[4 * i + 3] - 128;

        const int r_add = (1435 * v) >> 10;
        const int g_sub = (352  * u + 731 * v) >> 10;
        const int b_add = (1814 * u) >> 10;

        dst[6 * i + 0] = clamp(y0 + r_add);
        dst[6 * i + 1] = clamp(y0 - g_sub);
        dst[6 * i + 2] = clamp(y0 + b_add);
        dst[6 * i + 3] = clamp(y1 + r_add);
        dst[6 * i + 4] = clamp(y1 - g_sub);
        dst[6 * i + 5] = clamp(y1 + b_add);
    }
}

inline void yuyv_to_bgr8(const uint8_t * src, uint8_t * dst, int width, int height)
{
    auto clamp = [](int x) -> uint8_t {
        return static_cast<uint8_t>(x < 0 ? 0 : x > 255 ? 255 : x);
    };
    const int npairs = width * height / 2;
    for (int i = 0; i < npairs; ++i) {
        const int y0 = src[4 * i + 0];
        const int u  = src[4 * i + 1] - 128;
        const int y1 = src[4 * i + 2];
        const int v  = src[4 * i + 3] - 128;

        const int r_add = (1435 * v) >> 10;
        const int g_sub = (352  * u + 731 * v) >> 10;
        const int b_add = (1814 * u) >> 10;

        dst[6 * i + 0] = clamp(y0 + b_add);
        dst[6 * i + 1] = clamp(y0 - g_sub);
        dst[6 * i + 2] = clamp(y0 + r_add);
        dst[6 * i + 3] = clamp(y1 + b_add);
        dst[6 * i + 4] = clamp(y1 - g_sub);
        dst[6 * i + 5] = clamp(y1 + r_add);
    }
}

// Extracts only the Y (luma) channel from YUYV — no chroma math needed.
inline void yuyv_to_gray8(const uint8_t * src, uint8_t * dst, int width, int height)
{
    for (int i = 0; i < width * height; ++i) {
        dst[i] = src[i * 2];  // Y bytes sit at every even position
    }
}

}  // namespace usb_cam
