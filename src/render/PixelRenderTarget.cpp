#include "PixelRenderTarget.h"
#include <string.h>

namespace render {

PixelRenderTarget::PixelRenderTarget()
    : width_(68u),
      height_(120u),
      scale_(2u) {
    memset(buf_, 0, sizeof(buf_));
}

bool PixelRenderTarget::configure(uint16_t logicalW, uint16_t logicalH, uint8_t scale) {
    if (logicalW == 0u || logicalH == 0u || scale == 0u) {
        return false;
    }
    const size_t total = static_cast<size_t>(logicalW) * static_cast<size_t>(logicalH);
    if (total > kMaxPixels) {
        return false;
    }
    width_  = logicalW;
    height_ = logicalH;
    scale_  = scale;
    return true;
}

void PixelRenderTarget::clear(uint16_t colorRgb565) {
    const size_t total = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    if (colorRgb565 == 0u) {
        memset(buf_, 0, total * sizeof(uint16_t));
        return;
    }
    for (size_t i = 0; i < total; ++i) {
        buf_[i] = colorRgb565;
    }
}

void PixelRenderTarget::putPixel(int32_t x, int32_t y, uint16_t colorRgb565) {
    if (x < 0 || y < 0 || x >= static_cast<int32_t>(width_) || y >= static_cast<int32_t>(height_)) {
        return;
    }
    buf_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)] = colorRgb565;
}

void PixelRenderTarget::drawHLine(int32_t x, int32_t y, int32_t w, uint16_t colorRgb565) {
    if (w <= 0 || y < 0 || y >= static_cast<int32_t>(height_)) {
        return;
    }
    int32_t x0 = (x < 0) ? 0 : x;
    int32_t x1 = x + w;
    if (x1 > static_cast<int32_t>(width_)) {
        x1 = static_cast<int32_t>(width_);
    }
    if (x0 >= x1) {
        return;
    }
    uint16_t* row = buf_ + static_cast<size_t>(y) * static_cast<size_t>(width_);
    for (int32_t px = x0; px < x1; ++px) {
        row[px] = colorRgb565;
    }
}

void PixelRenderTarget::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t colorRgb565) {
    if (w <= 0 || h <= 0) {
        return;
    }
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t y1 = y + h;
    if (y1 > static_cast<int32_t>(height_)) {
        y1 = static_cast<int32_t>(height_);
    }
    for (int32_t py = y0; py < y1; ++py) {
        drawHLine(x, py, w, colorRgb565);
    }
}

void PixelRenderTarget::drawVLine(int32_t x, int32_t y, int32_t h, uint16_t colorRgb565) {
    if (h <= 0 || x < 0 || x >= static_cast<int32_t>(width_)) {
        return;
    }
    int32_t y0 = (y < 0) ? 0 : y;
    int32_t y1 = y + h;
    if (y1 > static_cast<int32_t>(height_)) {
        y1 = static_cast<int32_t>(height_);
    }
    for (int32_t py = y0; py < y1; ++py) {
        buf_[static_cast<size_t>(py) * static_cast<size_t>(width_) + static_cast<size_t>(x)] = colorRgb565;
    }
}

void PixelRenderTarget::drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t colorRgb565) {
    if (w <= 0 || h <= 0) {
        return;
    }
    drawHLine(x, y, w, colorRgb565);
    if (h > 1) {
        drawHLine(x, y + h - 1, w, colorRgb565);
    }
    if (h > 2) {
        drawVLine(x, y + 1, h - 2, colorRgb565);
        if (w > 1) {
            drawVLine(x + w - 1, y + 1, h - 2, colorRgb565);
        }
    }
}

void PixelRenderTarget::drawCircle(int32_t cx, int32_t cy, int32_t r, uint16_t colorRgb565) {
    if (r < 0) return;
    if (r == 0) {
        putPixel(cx, cy, colorRgb565);
        return;
    }
    int32_t x = r;
    int32_t y = 0;
    int32_t err = 1 - x;
    while (x >= y) {
        putPixel(cx + x, cy + y, colorRgb565);
        putPixel(cx + y, cy + x, colorRgb565);
        putPixel(cx - y, cy + x, colorRgb565);
        putPixel(cx - x, cy + y, colorRgb565);
        putPixel(cx - x, cy - y, colorRgb565);
        putPixel(cx - y, cy - x, colorRgb565);
        putPixel(cx + y, cy - x, colorRgb565);
        putPixel(cx + x, cy - y, colorRgb565);
        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

void PixelRenderTarget::fillCircle(int32_t cx, int32_t cy, int32_t r, uint16_t colorRgb565) {
    if (r < 0) return;
    if (r == 0) {
        putPixel(cx, cy, colorRgb565);
        return;
    }
    int32_t x = r;
    int32_t y = 0;
    int32_t err = 1 - x;
    while (x >= y) {
        drawHLine(cx - x, cy + y, 2 * x + 1, colorRgb565);
        drawHLine(cx - x, cy - y, 2 * x + 1, colorRgb565);
        drawHLine(cx - y, cy + x, 2 * y + 1, colorRgb565);
        drawHLine(cx - y, cy - x, 2 * y + 1, colorRgb565);
        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

void PixelRenderTarget::presentNearest(uint16_t* dstBuf, uint16_t dstW, uint16_t dstH) const {
    if (dstBuf == nullptr || width_ == 0u || height_ == 0u || scale_ == 0u) {
        return;
    }

    const uint16_t s = scale_;
    for (uint16_t sy = 0; sy < height_; ++sy) {
        const uint16_t* srcRow = buf_ + static_cast<size_t>(sy) * static_cast<size_t>(width_);
        const uint16_t dyBase  = static_cast<uint16_t>(sy * s);
        if (dyBase >= dstH) {
            break;
        }

        // 先展开写入首行，再 memcpy 复制到同组其余 (s - 1) 行，极速最近邻放大
        uint16_t* firstDstRow = dstBuf + static_cast<size_t>(dyBase) * static_cast<size_t>(dstW);
        uint16_t dx = 0u;
        if (s == 2u) {
            for (uint16_t sx = 0; sx < width_ && dx < dstW; ++sx) {
                const uint16_t col = srcRow[sx];
                firstDstRow[dx++] = col;
                if (dx < dstW) {
                    firstDstRow[dx++] = col;
                }
            }
        } else if (s == 3u) {
            for (uint16_t sx = 0; sx < width_ && dx < dstW; ++sx) {
                const uint16_t col = srcRow[sx];
                firstDstRow[dx++] = col;
                if (dx < dstW) firstDstRow[dx++] = col;
                if (dx < dstW) firstDstRow[dx++] = col;
            }
        } else {
            for (uint16_t sx = 0; sx < width_ && dx < dstW; ++sx) {
                const uint16_t col = srcRow[sx];
                for (uint16_t k = 0; k < s && dx < dstW; ++k) {
                    firstDstRow[dx++] = col;
                }
            }
        }

        const size_t rowBytes = static_cast<size_t>(dstW) * sizeof(uint16_t);
        for (uint16_t ry = 1u; ry < s; ++ry) {
            const uint16_t dy = static_cast<uint16_t>(dyBase + ry);
            if (dy >= dstH) {
                break;
            }
            memcpy(dstBuf + static_cast<size_t>(dy) * static_cast<size_t>(dstW), firstDstRow, rowBytes);
        }
    }
}

namespace {

inline uint16_t swap16(uint16_t v) {
    return static_cast<uint16_t>((v >> 8) | (v << 8));
}

// 计算 RGB565 近似感知亮度（纯整数，极速）
inline uint32_t luma565(uint16_t c) {
    const uint32_t r = (c >> 11) & 0x1Fu;
    const uint32_t g = (c >>  5) & 0x3Fu;
    const uint32_t b =  c        & 0x1Fu;
    return r * 6u + g * 5u + b * 2u;
}

struct Rgb8 {
    uint8_t r, g, b;
};

// 暖火场景精选 16 色有限调色板（壁炉/蜡烛/锻造炉：与火柴模式同源的 5 阶锐利火焰 + 木质/蜡体/暗铁色阶）
static constexpr Rgb8 kWarmFirePalette[] = {
    {  6,  14,  18}, // 0: 深暗夜底
    { 28,  20,  22}, // 1: 极暗铁/炭黑
    { 54,  48,  52}, // 2: 暗锻铁/铁砧体
    { 94,  96, 108}, // 3: 冷钢高光/铁砧面
    { 76,  42,  24}, // 4: 深棕木影/暗褐
    {132,  76,  38}, // 5: 暖棕木柴/烘烤褐
    {192, 148,  98}, // 6: 浅木/蜡体暗面
    {236, 214, 172}, // 7: 奶油蜡体/木杆亮面
    {126,  28,  14}, // 8: 暗红余烬/樱桃红铁
    {188,  46,  14}, // 9: 炽红炭火/红热工件
    {234,  92,  14}, // 10: 火焰外沿橙红（与火柴模式一致）
    {255, 152,  12}, // 11: 火焰金橙
    {255, 218,  20}, // 12: 火焰亮黄
    {255, 246, 122}, // 13: 高亮浅黄
    {255, 253, 210}, // 14: 奶油黄白核心
    { 76,  72,  72}, // 15: 灰烬/冷烟
};

// 酒精灯精选 14 色有限调色板（深暗夜底 + 冷青玻璃 + 编织棉芯 + 5 阶锐利清透蓝焰）
static constexpr Rgb8 kSpiritBluePalette[] = {
    {  4,  10,  16}, // 0: 深冷暗夜底
    { 22,  32,  42}, // 1: 暗冷玻璃底
    { 48,  66,  78}, // 2: 玻璃暗折射/金属座
    { 86, 110, 124}, // 3: 玻璃主体/酒精液
    {138, 168, 182}, // 4: 玻璃亮边/弯月面
    {208, 228, 236}, // 5: 玻璃锐利高光
    {176, 168, 150}, // 6: 浸润棉芯暗面
    {228, 220, 202}, // 7: 白色编织棉芯亮面
    { 40,  26,  20}, // 8: 棉芯顶端焦黑
    { 28,  52, 168}, // 9: 蓝焰外沿深靛蓝
    { 36, 108, 236}, // 10: 蓝焰主钴蓝
    { 64, 178, 255}, // 11: 蓝焰亮青蓝
    {152, 224, 255}, // 12: 蓝焰浅冰青
    {232, 248, 255}, // 13: 蓝焰苍白核心
};

inline uint16_t packRgb565(uint8_t r, uint8_t g, uint8_t b, bool byteSwap) {
    const uint16_t out = static_cast<uint16_t>(((static_cast<uint32_t>(r) & 0xF8u) << 8) |
                                               ((static_cast<uint32_t>(g) & 0xFCu) << 3) |
                                                (static_cast<uint32_t>(b) >> 3));
    return byteSwap ? swap16(out) : out;
}

// 将像素精准吸附到有限像素艺术调色板（去除平滑渐变糊感，形成清晰硬朗的像素色块）
inline uint16_t mapToPixelPalette(uint16_t c, PixelPaletteStyle style, bool byteSwap) {
    if (c == 0u) {
        const Rgb8& bg = (style == PixelPaletteStyle::SPIRIT_BLUE) ? kSpiritBluePalette[0] : kWarmFirePalette[0];
        return packRgb565(bg.r, bg.g, bg.b, byteSwap);
    }
    if (byteSwap) c = swap16(c);

    const int32_t r = static_cast<int32_t>(((c >> 11) & 0x1Fu) << 3);
    const int32_t g = static_cast<int32_t>(((c >>  5) & 0x3Fu) << 2);
    const int32_t b = static_cast<int32_t>(( c        & 0x1Fu) << 3);

    // 极暗柔边直接硬截断至深夜底，消除普通模式下软绵绵的半透明火焰外雾，让像素边缘刀锋清晰
    if (r < 24 && g < 20 && b < 22) {
        const Rgb8& bg = (style == PixelPaletteStyle::SPIRIT_BLUE) ? kSpiritBluePalette[0] : kWarmFirePalette[0];
        return packRgb565(bg.r, bg.g, bg.b, byteSwap);
    }

    const Rgb8* pal = (style == PixelPaletteStyle::SPIRIT_BLUE) ? kSpiritBluePalette : kWarmFirePalette;
    const size_t n  = (style == PixelPaletteStyle::SPIRIT_BLUE)
                          ? (sizeof(kSpiritBluePalette) / sizeof(kSpiritBluePalette[0]))
                          : (sizeof(kWarmFirePalette) / sizeof(kWarmFirePalette[0]));

    size_t bestIdx = 0u;
    int32_t bestDist = 0x7FFFFFFF;
    for (size_t i = 0; i < n; ++i) {
        const int32_t dr = r - static_cast<int32_t>(pal[i].r);
        const int32_t dg = g - static_cast<int32_t>(pal[i].g);
        const int32_t db = b - static_cast<int32_t>(pal[i].b);
        // 感知加权欧氏距离（绿色与红色权重更高，确保火焰色阶分层精准）
        const int32_t dist = dr * dr * 3 + dg * dg * 4 + db * db * 2;
        if (dist < bestDist) {
            bestDist = dist;
            bestIdx = i;
        }
    }

    return packRgb565(pal[bestIdx].r, pal[bestIdx].g, pal[bestIdx].b, byteSwap);
}

} // namespace

void PixelRenderTarget::pixelizeFrameInPlace(uint16_t* frameBuf,
                                             uint16_t dstW,
                                             uint16_t dstH,
                                             uint8_t scale,
                                             bool byteSwap,
                                             PixelPaletteStyle style) {
    if (frameBuf == nullptr || dstW == 0u || dstH == 0u || scale < 2u) {
        return;
    }

    const uint16_t logW = static_cast<uint16_t>((dstW + scale - 1u) / scale);
    const uint16_t logH = static_cast<uint16_t>((dstH + scale - 1u) / scale);
    if (!configure(logW, logH, scale)) {
        return;
    }

    // Pass 1：亮点保形重采样 + 有限精选像素调色板吸附（零均值模糊、零渐变糊边）
    for (uint16_t sy = 0; sy < logH; ++sy) {
        const uint16_t y0 = static_cast<uint16_t>(sy * scale);
        const uint16_t y1 = (y0 + 1u < dstH) ? static_cast<uint16_t>(y0 + 1u) : y0;
        const uint16_t* row0 = frameBuf + static_cast<size_t>(y0) * dstW;
        const uint16_t* row1 = frameBuf + static_cast<size_t>(y1) * dstW;
        uint16_t* outRow = buf_ + static_cast<size_t>(sy) * logW;

        for (uint16_t sx = 0; sx < logW; ++sx) {
            const uint16_t x0 = static_cast<uint16_t>(sx * scale);
            const uint16_t x1 = (x0 + 1u < dstW) ? static_cast<uint16_t>(x0 + 1u) : x0;

            const uint16_t p00 = row0[x0];
            const uint16_t p10 = row0[x1];
            const uint16_t p01 = row1[x0];
            const uint16_t p11 = row1[x1];

            uint16_t chosen = p00;
            // 若采样块内有明显高亮火花或冷钢/玻璃高光，保留最亮像素防止细节丢失
            const uint32_t l00 = luma565(byteSwap ? swap16(p00) : p00);
            const uint32_t l10 = luma565(byteSwap ? swap16(p10) : p10);
            const uint32_t l01 = luma565(byteSwap ? swap16(p01) : p01);
            const uint32_t l11 = luma565(byteSwap ? swap16(p11) : p11);

            uint32_t maxL = l00;
            uint16_t maxP = p00;
            if (l10 > maxL) { maxL = l10; maxP = p10; }
            if (l01 > maxL) { maxL = l01; maxP = p01; }
            if (l11 > maxL) { maxL = l11; maxP = p11; }

            if (maxL >= 210u && maxL > l00 + 85u) {
                chosen = maxP;
            }
            outRow[sx] = mapToPixelPalette(chosen, style, byteSwap);
        }
    }

    // Pass 2：严格整数倍最近邻写回原帧缓冲
    presentNearest(frameBuf, dstW, dstH);
}

} // namespace render
