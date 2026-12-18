#pragma once
#include <stdint.h>
#include "../render/PixelPalette.h"
#include "../render/PixelRenderTarget.h"

namespace flame {
class FlameEngine;
}

namespace scene {

class MiniForgeScene;

/**
 * @brief P5 锻造炉场景专属像素艺术调色板（Dark Fantasy / Industrial 16-bit Pixel Art）
 *
 * 严格区分五大材质色系：
 * - 厚重铁砧（冷铁灰 5 阶 + 炭火/工件局部暖反光）
 * - 锻造工件（严格来自 MetalThermalModel 的 6 阶离散高温金属色阶）
 * - 炭火余烬（焦黑炭壳 / 灰烬 / 3 阶暗红-橙-炽热余烬）
 * - 铁匠铁锤（冷锻钢 3 阶 + 独立温润木柄 3 阶）
 * - 工业暗境与熔融火花（深暗炉膛 + 离散烟气 + 4 阶熔融火花）
 */
struct MiniForgePixelPalette {
    // 铁砧
    uint16_t anvilShadow;
    uint16_t anvilDark;
    uint16_t anvilBase;
    uint16_t anvilLight;
    uint16_t anvilHighlight;
    uint16_t anvilWarmMid;
    uint16_t anvilWarmBot;

    // 工件（6 阶高温金属离散色阶）
    uint16_t coldMetal;
    uint16_t darkRed;
    uint16_t redHot;
    uint16_t orangeHot;
    uint16_t yellowHot;
    uint16_t hotHighlight;

    // 燃料与余烬
    uint16_t coalDark;
    uint16_t coalBase;
    uint16_t coalAsh;
    uint16_t emberRed;
    uint16_t emberOrange;
    uint16_t emberHot;

    // 铁锤
    uint16_t hammerShadow;
    uint16_t hammerMetal;
    uint16_t hammerHighlight;
    uint16_t handleDark;
    uint16_t handleBase;
    uint16_t handleLight;

    // 环境与烟气
    uint16_t backgroundDark;
    uint16_t hearthShadow;
    uint16_t hearthWall;
    uint16_t glowFar;
    uint16_t glowMid;
    uint16_t glowNear;
    uint16_t smokeDark;
    uint16_t smokeLight;

    // 火花（保留熔融亮核与暗边层次）
    uint16_t sparkHot;
    uint16_t sparkBright;
    uint16_t sparkOrange;
    uint16_t sparkDim;

    // 炉火 5 阶暖焰
    render::PixelPalette flame5;

    static MiniForgePixelPalette make(bool byteSwap);
};

/**
 * @brief P5 微型锻造炉独立原生 Pixel Art Renderer
 *
 * 直接消费 MiniForgeScene 现有全部模拟状态：
 * - MetalThermalModel（9 区段空间温度场 + 独立撞击闪光）
 * - WorkpieceDeformationModel（13 节点塑性形变 + 20 槽位永久锤痕）
 * - ForgeFuelModel（18 块炭块独立燃耗/余烬/灰烬生命周期）
 * - ForgeHammerController（刚体半圆弧挥锤状态机）
 * - ForgeSpark[32]（熔融火星物理粒子，零改动）
 * 零逐帧动态内存分配，预计算静态铁砧几何基准。
 */
class MiniForgePixelRenderer {
public:
    static void render(render::PixelCanvas& pt,
                       uint16_t* dstBuf,
                       uint16_t dstW,
                       uint16_t dstH,
                       uint8_t scale,
                       bool byteSwap,
                       const flame::FlameEngine& engine,
                       const MiniForgeScene& scene);

private:
    struct AnvilGeomCache {
        bool    valid;
        uint8_t scale;
        int16_t hornTipX;
        int16_t faceL;
        int16_t faceR;
        int16_t heelR;
        int16_t faceTopY;
        int16_t faceBotY;
        int16_t waistL;
        int16_t waistR;
        int16_t waistBotY;
        int16_t baseL;
        int16_t baseR;
        int16_t baseBotY;
    };

    static AnvilGeomCache& anvilCache();
    static void ensureAnvilCache(uint8_t scale);

    static uint16_t mapMetalTemp(const MiniForgePixelPalette& pal, float temp);
    static uint16_t mapSparkColor(const MiniForgePixelPalette& pal,
                                  float lifeRatio,
                                  float brightness,
                                  bool highEnergy);

    static void drawBackgroundAndHearth(render::PixelCanvas& pt,
                                        const MiniForgePixelPalette& pal,
                                        const MiniForgeScene& scene,
                                        float invScale,
                                        uint8_t scale);
    static void drawCoalBed(render::PixelCanvas& pt,
                            const MiniForgePixelPalette& pal,
                            const MiniForgeScene& scene,
                            float invScale);
    static void drawAnvil(render::PixelCanvas& pt,
                          const MiniForgePixelPalette& pal,
                          const MiniForgeScene& scene,
                          const AnvilGeomCache& g,
                          int32_t ox,
                          int32_t oy);
    static void drawWorkpiece(render::PixelCanvas& pt,
                              const MiniForgePixelPalette& pal,
                              const MiniForgeScene& scene,
                              float invScale,
                              int32_t ox,
                              int32_t oy);
    static void drawImpactLocalGlow(render::PixelCanvas& pt,
                                    const MiniForgePixelPalette& pal,
                                    const MiniForgeScene& scene,
                                    float invScale,
                                    int32_t ox,
                                    int32_t oy);
    static void drawHammer(render::PixelCanvas& pt,
                           const MiniForgePixelPalette& pal,
                           const MiniForgeScene& scene,
                           float invScale,
                           int32_t ox,
                           int32_t oy);
    static void drawForgeSparks(render::PixelCanvas& pt,
                                const MiniForgePixelPalette& pal,
                                const MiniForgeScene& scene,
                                float invScale);
};

} // namespace scene
