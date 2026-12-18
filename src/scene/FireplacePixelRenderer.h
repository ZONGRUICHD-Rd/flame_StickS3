#pragma once
#include <stdint.h>
#include "../render/PixelRenderTarget.h"
#include "../render/PixelPalette.h"

namespace flame {
class FlameEngine;
}

namespace wood {
class WoodLifecycleSystem;
}

namespace scene {

class SparkSystem;

/**
 * @brief P2 壁炉专用有限像素调色板（16-bit 复古暖色调，层次分明）
 */
struct FireplacePixelPalette {
    uint16_t hearthDark;
    uint16_t stoneShadow;
    uint16_t stoneBase;
    uint16_t stoneLight;
    uint16_t woodDark;
    uint16_t woodToast;
    uint16_t woodBase;
    uint16_t woodLight;
    uint16_t woodCutCore;
    uint16_t emberDark;
    uint16_t emberHot;
    uint16_t ashDark;
    uint16_t ashLight;
    uint16_t smokeDim;
    uint16_t smokeMid;
    uint16_t sparkBright;
    uint16_t sparkFade;
    render::PixelPalette flame5;

    static FireplacePixelPalette make(bool byteSwap);
};

/**
 * @brief P2 壁炉原生像素艺术渲染器（与 Normal Renderer 完全独立，共享同一模拟状态）
 */
class FireplacePixelRenderer {
public:
    static void render(render::PixelCanvas& pt,
                       uint16_t* dstBuf,
                       uint16_t dstW,
                       uint16_t dstH,
                       uint8_t scale,
                       bool byteSwap,
                       const flame::FlameEngine& engine,
                       const wood::WoodLifecycleSystem& woodSys,
                       const SparkSystem* sparks,
                       float surfaceLight,
                       float emberLight,
                       float buoyX,
                       float buoyY);

private:
    static void drawHearthAndBricks(render::PixelCanvas& pt,
                                    const FireplacePixelPalette& pal,
                                    float surfaceLight,
                                    float emberLight,
                                    float buoyX);

    static void drawWoodLayer(render::PixelCanvas& pt,
                              const FireplacePixelPalette& pal,
                              const wood::WoodLifecycleSystem& woodSys,
                              float invScale,
                              bool backLayer);

    static void drawEmberBed(render::PixelCanvas& pt,
                             const FireplacePixelPalette& pal,
                             const wood::WoodLifecycleSystem& woodSys,
                             float invScale);

    static void drawSmoke(render::PixelCanvas& pt,
                          const FireplacePixelPalette& pal,
                          const wood::WoodLifecycleSystem& woodSys,
                          float invScale);

    static void drawSparks(render::PixelCanvas& pt,
                           const FireplacePixelPalette& pal,
                           const SparkSystem& sparks,
                           float invScale);
};

} // namespace scene
