#include "PixelGeometry.h"
#include <math.h>
#include <stdlib.h>

namespace render {

void PixelGeometry::drawLine(PixelCanvas& canvas,
                             int32_t x0,
                             int32_t y0,
                             int32_t x1,
                             int32_t y1,
                             uint16_t color) {
    int32_t dx = abs(x1 - x0);
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t dy = -abs(y1 - y0);
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx + dy;

    for (;;) {
        canvas.putPixel(x0, y0, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        const int32_t e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

void PixelGeometry::drawShadedThickLine(PixelCanvas& canvas,
                                        int32_t x0,
                                        int32_t y0,
                                        int32_t x1,
                                        int32_t y1,
                                        float halfWidthPx,
                                        uint16_t colLight,
                                        uint16_t colBase,
                                        uint16_t colShadow) {
    if (halfWidthPx <= 0.45f) {
        drawLine(canvas, x0, y0, x1, y1, colBase);
        return;
    }

    const float dx = static_cast<float>(x1 - x0);
    const float dy = static_cast<float>(y1 - y0);
    const float len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) {
        canvas.putPixel(x0, y0, colBase);
        return;
    }

    const float invLen = 1.0f / len;
    const float tx = dx * invLen;
    const float ty = dy * invLen;
    const float nx = -ty;
    const float ny =  tx;

    const int32_t pad = static_cast<int32_t>(ceilf(halfWidthPx)) + 1;
    const int32_t minX = ((x0 < x1) ? x0 : x1) - pad;
    const int32_t maxX = ((x0 > x1) ? x0 : x1) + pad;
    const int32_t minY = ((y0 < y1) ? y0 : y1) - pad;
    const int32_t maxY = ((y0 > y1) ? y0 : y1) + pad;

    const int32_t cw = static_cast<int32_t>(canvas.width());
    const int32_t ch = static_cast<int32_t>(canvas.height());

    for (int32_t py = minY; py <= maxY; ++py) {
        if (py < 0 || py >= ch) continue;
        const float relY = static_cast<float>(py - y0);
        for (int32_t px = minX; px <= maxX; ++px) {
            if (px < 0 || px >= cw) continue;
            const float relX = static_cast<float>(px - x0);

            const float sAlong = relX * tx + relY * ty;
            if (sAlong < -0.5f || sAlong > len + 0.5f) continue;

            const float fw = relX * nx + relY * ny;
            if (fabsf(fw) > halfWidthPx) continue;

            const float wNorm = fw / halfWidthPx;
            uint16_t col = colBase;
            if (wNorm < -0.35f) {
                col = colLight;
            } else if (wNorm > 0.35f) {
                col = colShadow;
            }
            canvas.putPixel(px, py, col);
        }
    }
}

} // namespace render
