#pragma once
#include <stdint.h>
#include "../render/PixelRenderTarget.h"
#include "../render/PixelPalette.h"

namespace flame {
class FlameEngine;
}

namespace scene {

class CandleScene;

/**
 * @brief P3 蜡烛模式专用像素调色板（安静、温暖、细腻，与壁炉风格区分）
 */
struct CandlePixelPalette {
    uint16_t bgDeep;
    uint16_t glowFar;
    uint16_t glowMid;
    uint16_t glowNear;

    uint16_t candleShadow;     // 偏冷灰褐阴影
    uint16_t candleDark;       // 较深暖褐轮廓/暗部
    uint16_t candleBase;       // 象牙白蜡体主体
    uint16_t candleLight;      // 受火光照亮暖黄白
    uint16_t candleHighlight;  // 少量蜡质反光高亮
    uint16_t candleSss;        // 顶部受热透光暖琥珀
    uint16_t candleSssMid;     // 顶部次级暖透光

    uint16_t waxPoolDark;      // 蜡池凹陷/烛芯周围阴影
    uint16_t waxPoolBase;      // 液态蜡主体
    uint16_t waxPoolLight;     // 液态蜡面反光高光

    uint16_t dripLiquid;       // 流动中液态蜡泪
    uint16_t dripLiquidHi;     // 液态蜡滴湿润高光
    uint16_t dripSolid;        // 已凝固哑光乳白蜡泪
    uint16_t dripSolidShade;   // 凝固蜡泪侧面/底部阴影

    uint16_t wickDark;         // 烛芯焦黑部分
    uint16_t wickBase;         // 烛芯主体
    uint16_t wickGlow;         // 烛芯顶端余热

    uint16_t smokeDim;
    uint16_t smokeMid;

    uint16_t flameBlue;        // 烛焰根部克制靛青心
    render::PixelPalette flame5; // 5 阶柔和像素烛焰

    static CandlePixelPalette make(bool byteSwap);
};

/**
 * @brief P3 蜡烛原生像素艺术渲染器（与 Normal Renderer 完全独立，共享同一份 CandleScene 状态）
 */
class CandlePixelRenderer {
public:
    static void render(render::PixelCanvas& pt,
                       uint16_t* dstBuf,
                       uint16_t dstW,
                       uint16_t dstH,
                       uint8_t scale,
                       bool byteSwap,
                       const flame::FlameEngine& engine,
                       const CandleScene& scene);

private:
    static void drawCandleBodyAndPool(render::PixelCanvas& pt,
                                      const CandlePixelPalette& pal,
                                      const CandleScene& scene,
                                      float invScale,
                                      uint8_t scale);
    static void drawWaxDrips(render::PixelCanvas& pt,
                             const CandlePixelPalette& pal,
                             const CandleScene& scene,
                             float invScale);
    static void drawWick(render::PixelCanvas& pt,
                         const CandlePixelPalette& pal,
                         const CandleScene& scene,
                         float invScale,
                         int32_t& outTipX,
                         int32_t& outTipY);
    static void drawSmoke(render::PixelCanvas& pt,
                          const CandlePixelPalette& pal,
                          const CandleScene& scene,
                          float invScale);
};

} // namespace scene
