#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../flame/FlamePalette.h"

namespace render {

/**
 * @brief 材质语义色阶索引（并非所有材质都需要全部 7 阶，按需填充即可）
 */
enum class PixelShadeSlot : uint8_t {
    SHADOW = 0,
    DARK,
    BASE,
    LIGHT,
    HIGHLIGHT,
    HOT,
    ACCENT,
    COUNT
};

/**
 * @brief 场景独立调色板容器（固定容量 16 色 RGB565，零堆分配）
 */
struct PixelPalette {
    static constexpr size_t kMaxColors = 16;

    uint16_t colors[kMaxColors];
    uint8_t  count;
    bool     byteSwapped;

    static inline uint16_t pack(uint8_t r, uint8_t g, uint8_t b, bool byteSwap) {
        const uint16_t c = flame::FlamePalette::rgb565(r, g, b);
        return byteSwap ? flame::FlamePalette::swap16(c) : c;
    }

    inline uint16_t at(uint8_t idx) const {
        return (idx < count) ? colors[idx] : colors[0];
    }

    inline uint16_t shade(PixelShadeSlot slot) const {
        const uint8_t idx = static_cast<uint8_t>(slot);
        return (idx < count) ? colors[idx] : colors[0];
    }

    /**
     * @brief 示例：5 阶标准暖焰像素调色板（外沿橙红 -> 金橙 -> 亮黄 -> 浅黄 -> 奶油黄白核）
     */
    static inline PixelPalette makeWarmFlame5(bool byteSwap) {
        PixelPalette p{};
        p.byteSwapped = byteSwap;
        p.count       = 5u;
        p.colors[0]   = pack(234,  92,  14, byteSwap);
        p.colors[1]   = pack(255, 152,  12, byteSwap);
        p.colors[2]   = pack(255, 218,  20, byteSwap);
        p.colors[3]   = pack(255, 246, 122, byteSwap);
        p.colors[4]   = pack(255, 253, 210, byteSwap);
        return p;
    }
};

} // namespace render
