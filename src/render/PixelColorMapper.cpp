#include "PixelColorMapper.h"
#include "../flame/FlameField.h"
#include <math.h>

namespace render {

namespace {

inline float clampf(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

} // namespace

uint8_t PixelColorMapper::quantizeUnit(float value01, uint8_t levels) {
    if (levels <= 1u) return 0u;
    const float v = clampf(value01, 0.0f, 0.9999f);
    const uint32_t idx = static_cast<uint32_t>(v * static_cast<float>(levels));
    return (idx >= levels) ? static_cast<uint8_t>(levels - 1u) : static_cast<uint8_t>(idx);
}

void PixelColorMapper::renderFlameField5(PixelCanvas& canvas,
                                       const flame::FlameField& field,
                                       const PixelPalette& flame5Pal) {
    const uint16_t pw   = canvas.width();
    const uint16_t ph   = canvas.height();
    const uint16_t srcW = field.width();
    const uint16_t srcH = field.height();
    const uint16_t* fieldData = field.data();
    if (fieldData == nullptr || pw == 0u || ph == 0u || srcW == 0u || srcH == 0u) {
        return;
    }

    const uint16_t c0 = flame5Pal.at(0u);
    const uint16_t c1 = flame5Pal.at(1u);
    const uint16_t c2 = flame5Pal.at(2u);
    const uint16_t c3 = flame5Pal.at(3u);
    const uint16_t c4 = flame5Pal.at(4u);

    for (uint16_t py = 0; py < ph; ++py) {
        const float fy = (static_cast<float>(py) + 0.5f) * static_cast<float>(srcH) / static_cast<float>(ph) - 0.5f;
        const int32_t iy0 = static_cast<int32_t>(clampf(floorf(fy), 0.0f, static_cast<float>(srcH - 1u)));
        const int32_t iy1 = (iy0 + 1 < static_cast<int32_t>(srcH)) ? (iy0 + 1) : iy0;
        const float wy = clampf(fy - static_cast<float>(iy0), 0.0f, 1.0f);

        const uint16_t* row0 = fieldData + static_cast<size_t>(iy0) * srcW;
        const uint16_t* row1 = fieldData + static_cast<size_t>(iy1) * srcW;

        for (uint16_t px = 0; px < pw; ++px) {
            const float fx = (static_cast<float>(px) + 0.5f) * static_cast<float>(srcW) / static_cast<float>(pw) - 0.5f;
            const int32_t ix0 = static_cast<int32_t>(clampf(floorf(fx), 0.0f, static_cast<float>(srcW - 1u)));
            const int32_t ix1 = (ix0 + 1 < static_cast<int32_t>(srcW)) ? (ix0 + 1) : ix0;
            const float wx = clampf(fx - static_cast<float>(ix0), 0.0f, 1.0f);

            const float t0 = static_cast<float>(row0[ix0]) + (static_cast<float>(row0[ix1]) - static_cast<float>(row0[ix0])) * wx;
            const float t1 = static_cast<float>(row1[ix0]) + (static_cast<float>(row1[ix1]) - static_cast<float>(row1[ix0])) * wx;
            const float temp = t0 + (t1 - t0) * wy;

            if (temp >= 45500.0f) {
                canvas.putPixel(px, py, c4);
            } else if (temp >= 32500.0f) {
                canvas.putPixel(px, py, c3);
            } else if (temp >= 20500.0f) {
                canvas.putPixel(px, py, c2);
            } else if (temp >= 11500.0f) {
                canvas.putPixel(px, py, c1);
            } else if (temp >= 5200.0f) {
                canvas.putPixel(px, py, c0);
            }
        }
    }
}

void PixelColorMapper::drawPixelWarmGlow(PixelCanvas& canvas,
                                         float centerPxX,
                                         float centerPxY,
                                         float maxRadiusPx,
                                         float power,
                                         uint16_t colFar,
                                         uint16_t colMid,
                                         uint16_t colNear) {
    if (power <= 0.05f || maxRadiusPx <= 1.0f) {
        return;
    }

    const int32_t pw = static_cast<int32_t>(canvas.width());
    const int32_t ph = static_cast<int32_t>(canvas.height());
    const float invMaxR = 1.0f / maxRadiusPx;

    const int32_t y0 = static_cast<int32_t>(floorf(centerPxY - maxRadiusPx));
    const int32_t y1 = static_cast<int32_t>(ceilf (centerPxY + maxRadiusPx));
    const int32_t x0 = static_cast<int32_t>(floorf(centerPxX - maxRadiusPx));
    const int32_t x1 = static_cast<int32_t>(ceilf (centerPxX + maxRadiusPx));

    for (int32_t py = y0; py <= y1; ++py) {
        if (py < 0 || py >= ph) continue;
        const float dy = (static_cast<float>(py) - centerPxY) * invMaxR;
        const float dy2 = dy * dy;
        if (dy2 >= 1.0f) continue;

        for (int32_t px = x0; px <= x1; ++px) {
            if (px < 0 || px >= pw) continue;
            const float dx = (static_cast<float>(px) - centerPxX) * invMaxR;
            const float d2 = dx * dx + dy2;
            if (d2 >= 1.0f) continue;

            const float lv = (1.0f - sqrtf(d2)) * power;
            const bool dither = (((px & 1) ^ (py & 1)) != 0);
            if (lv > 0.62f || (lv > 0.52f && dither)) {
                canvas.putPixel(px, py, colNear);
            } else if (lv > 0.34f || (lv > 0.25f && dither)) {
                canvas.putPixel(px, py, colMid);
            } else if (lv > 0.14f || (lv > 0.08f && dither)) {
                canvas.putPixel(px, py, colFar);
            }
        }
    }
}

} // namespace render
