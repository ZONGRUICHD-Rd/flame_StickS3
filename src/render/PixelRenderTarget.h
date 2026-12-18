#pragma once
#include <stddef.h>
#include <stdint.h>

namespace render {

/**
 * @brief 全局像素模式精选有限调色板风格（决定色块锐利度与像素美术质感）
 */
enum class PixelPaletteStyle : uint8_t {
    WARM_FIRE = 0,   // 壁炉 / 蜡烛 / 锻造炉（16色暖火+木质+暗铁精选调色板）
    SPIRIT_BLUE = 1, // 酒精灯（14色清透蓝焰+冷青玻璃+棉芯精选调色板）
};

/**
 * @brief 低分辨率离屏像素画布与可控整数倍最近邻放大器（Phase P1）
 *
 * 特性：
 * - 单静态 RGB565 缓冲（最大 68x120 = 16.3 KB），启动时分配一次，零逐帧堆分配。
 * - 支持 68x120（2x 最近邻放大至 135x240）与 45x80（3x 最近邻放大至 135x240）。
 * - 纯手写整数倍最近邻复制，绝不使用平滑插值，100% 保证锐利清晰的像素边缘与正确纵横比。
 */
class PixelRenderTarget {
public:
    static constexpr uint16_t kMaxW      = 120;
    static constexpr uint16_t kMaxH      = 120;
    static constexpr size_t   kMaxPixels = 68u * 120u; // 8160 px = 16.3 KB

    PixelRenderTarget();

    /**
     * @brief 配置逻辑像素分辨率与整数放大倍率（例如 68x120 scale=2 或 45x80 scale=3）
     */
    bool configure(uint16_t logicalW, uint16_t logicalH, uint8_t scale);

    void clear(uint16_t colorRgb565);
    void putPixel(int32_t x, int32_t y, uint16_t colorRgb565);
    void drawHLine(int32_t x, int32_t y, int32_t w, uint16_t colorRgb565);
    void drawVLine(int32_t x, int32_t y, int32_t h, uint16_t colorRgb565);
    void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t colorRgb565);
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t colorRgb565);
    void drawCircle(int32_t cx, int32_t cy, int32_t r, uint16_t colorRgb565);
    void fillCircle(int32_t cx, int32_t cy, int32_t r, uint16_t colorRgb565);

    /**
     * @brief 将低分辨率画布以严格整数倍最近邻方式放大复制到目标帧缓冲（如 135x240 / 240x135）
     */
    void presentNearest(uint16_t* dstBuf, uint16_t dstW, uint16_t dstH) const;

    /**
     * @brief 全场景精致像素化后处理（亮点保形重采样 + 有限精选调色板吸附 + 整数倍最近邻输出）
     *        供壁炉/蜡烛/酒精灯/锻造炉共享，呈现出与火柴像素模式一致的清晰色块与硬朗像素边缘。
     */
    void pixelizeFrameInPlace(uint16_t* frameBuf,
                              uint16_t dstW,
                              uint16_t dstH,
                              uint8_t scale,
                              bool byteSwap,
                              PixelPaletteStyle style = PixelPaletteStyle::WARM_FIRE);

    inline uint16_t  width() const { return width_; }
    inline uint16_t  height() const { return height_; }
    inline uint8_t   scale() const { return scale_; }
    inline uint16_t* buffer() { return buf_; }
    inline const uint16_t* buffer() const { return buf_; }
    inline size_t    usedBytes() const { return static_cast<size_t>(width_) * static_cast<size_t>(height_) * sizeof(uint16_t); }

private:
    uint16_t buf_[kMaxPixels];
    uint16_t width_;
    uint16_t height_;
    uint8_t  scale_;
};

// P1 Foundation 统一画布语义别名
using PixelCanvas = PixelRenderTarget;

} // namespace render
