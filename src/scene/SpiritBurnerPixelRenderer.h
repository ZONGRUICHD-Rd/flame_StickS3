#pragma once
#include <stdint.h>
#include "../render/PixelRenderTarget.h"

namespace flame {
class FlameEngine;
}

namespace scene {

class SpiritBurnerScene;

/**
 * @brief P4 酒精灯场景专属像素艺术调色板（16-bit 复古实验室质感）
 *
 * 严格区分五大材质色系：
 * - 透明玻璃（冷灰蓝轮廓 + 非连续高光，中央透出背景与内部结构）
 * - 酒精液体（清透青碧色系 + 阶梯弯月面高光）
 * - 编织棉芯（干燥米白 / 浸润灰青 / 焦黑炭化 / 余热橙红）
 * - 金属灯芯座（硬质冷枪灰 4 阶）
 * - 酒精蓝焰（4 阶集中钴蓝 -> 青蓝 -> 冰白 -> 炽热核心）
 */
struct SpiritBurnerPixelPalette {
    uint16_t bgDeep;
    uint16_t glowFar;
    uint16_t glowMid;
    uint16_t glowNear;

    uint16_t glassEdgeDark;
    uint16_t glassEdge;
    uint16_t glassBase;
    uint16_t glassHighlight;
    uint16_t glassReflection;
    uint16_t glassWarmRefl;

    uint16_t alcoholDark;
    uint16_t alcoholBase;
    uint16_t alcoholLight;
    uint16_t alcoholHighlight;

    uint16_t wickDark;
    uint16_t wickBase;
    uint16_t wickWet;
    uint16_t wickCharred;
    uint16_t wickGlow;

    uint16_t metalShadow;
    uint16_t metalBase;
    uint16_t metalLight;
    uint16_t metalHighlight;

    uint16_t flameOuter;
    uint16_t flameBody;
    uint16_t flameCore;
    uint16_t flameHotspot;

    uint16_t smokeDim;
    uint16_t smokeMid;

    static SpiritBurnerPixelPalette make(bool byteSwap);
};

/**
 * @brief P4 酒精灯独立原生 Pixel Art Renderer
 *
 * 复用 SpiritBurnerScene 的全部物理模拟状态（酒精液位、倾斜液面、弯月面、棉芯浸润/炭化/卷曲、
 * 火焰模拟场、灯帽开合动画与 IMU 响应），零逐帧动态内存分配，预计算静态玻璃容器轮廓。
 */
class SpiritBurnerPixelRenderer {
public:
    static void render(render::PixelCanvas& pt,
                       uint16_t* dstBuf,
                       uint16_t dstW,
                       uint16_t dstH,
                       uint8_t scale,
                       bool byteSwap,
                       const flame::FlameEngine& engine,
                       const SpiritBurnerScene& scene);

private:
    static constexpr uint16_t kMaxCachedH = 128u;

    struct BottleProfileCache {
        bool     valid;
        uint16_t logW;
        uint16_t logH;
        uint8_t  scale;
        float    cxP;
        int16_t  neckTopY;
        int16_t  shoulderY;
        int16_t  innerBotY;
        int16_t  bottleBotY;
        float    outerHalfW[kMaxCachedH];
        float    innerHalfW[kMaxCachedH];
    };

    static BottleProfileCache& profileCache();
    static void ensureProfileCache(uint16_t logW,
                                   uint16_t logH,
                                   uint8_t scale,
                                   const SpiritBurnerScene& scene);

    static void drawBackgroundGlow(render::PixelCanvas& pt,
                                   const SpiritBurnerPixelPalette& pal,
                                   const SpiritBurnerScene& scene,
                                   float invScale,
                                   uint8_t scale);
    static void drawBottleWickRope(render::PixelCanvas& pt,
                                   const SpiritBurnerPixelPalette& pal,
                                   const SpiritBurnerScene& scene,
                                   float invScale);
    static void drawAlcoholLiquid(render::PixelCanvas& pt,
                                  const SpiritBurnerPixelPalette& pal,
                                  const SpiritBurnerScene& scene,
                                  const BottleProfileCache& prof,
                                  float invScale);
    static void drawGlassVessel(render::PixelCanvas& pt,
                                const SpiritBurnerPixelPalette& pal,
                                const SpiritBurnerScene& scene,
                                const BottleProfileCache& prof,
                                float invScale);
    static void drawMetalCollarAndWick(render::PixelCanvas& pt,
                                       const SpiritBurnerPixelPalette& pal,
                                       const SpiritBurnerScene& scene,
                                       float invScale);
    static void drawSpiritFlame(render::PixelCanvas& pt,
                                const SpiritBurnerPixelPalette& pal,
                                const flame::FlameEngine& engine,
                                const SpiritBurnerScene& scene,
                                float invScale);
    static void drawAfterSmoke(render::PixelCanvas& pt,
                               const SpiritBurnerPixelPalette& pal,
                               const SpiritBurnerScene& scene,
                               float invScale);
    static void drawGlassCap(render::PixelCanvas& pt,
                             const SpiritBurnerPixelPalette& pal,
                             const SpiritBurnerScene& scene,
                             float invScale);
};

} // namespace scene
