#pragma once
#include <stdint.h>
#include "../render/PixelRenderTarget.h"
#include "SparklerParticleModel.h"

namespace scene {

enum class SparklerState : uint8_t;

/**
 * @brief 仙女棒专属像素调色板（高对比度金色火花 + 碳化涂层 + 暗银手柄）
 */
struct SparklerPixelPalette {
    uint16_t bgDeep;

    // 火花与核心 5 阶金色系
    uint16_t sparkWhite;
    uint16_t sparkYellow;
    uint16_t sparkGold;
    uint16_t sparkOrange;
    uint16_t sparkDimOrange;

    // 余烬
    uint16_t emberRed;

    // 药剂涂层（未燃烧颗粒）
    uint16_t coatDark;
    uint16_t coatMid;
    uint16_t coatLight;

    // 已燃烧黑化残渣
    uint16_t burntDark;
    uint16_t burntMid;

    // 裸露金属手柄
    uint16_t wireBody;
    uint16_t wireSpec;

    static SparklerPixelPalette make(bool byteSwap);
};

/**
 * @brief 仙女棒原生像素艺术渲染器（共享 SparklerScene 物理与生命周期，独立像素表现）
 */
class SparklerPixelRenderer {
public:
    static void render(render::PixelCanvas& pt,
                       uint16_t* dstBuf,
                       uint16_t dstW,
                       uint16_t dstH,
                       uint8_t scale,
                       bool byteSwap,
                       SparklerState state,
                       float stateElapsed,
                       float ignitingDur,
                       float fadingDur,
                       float emberDur,
                       float corePhase,
                       float flashIntensity,
                       float coreX,
                       float coreY,
                       const SparklerParticleModel& particles);

private:
    static void drawRod(render::PixelCanvas& pt,
                        const SparklerPixelPalette& pal,
                        SparklerState state,
                        int32_t lx,
                        int32_t ly,
                        int32_t coatedStartY,
                        int32_t coatedEndY,
                        int32_t logicalH);
    static void drawCore(render::PixelCanvas& pt,
                         const SparklerPixelPalette& pal,
                         SparklerState state,
                         float stateElapsed,
                         float ignitingDur,
                         float fadingDur,
                         float emberDur,
                         float corePhase,
                         float flashIntensity,
                         int32_t lx,
                         int32_t ly);
    static void drawSparks(render::PixelCanvas& pt,
                           const SparklerPixelPalette& pal,
                           const SparklerParticleModel& particles,
                           float invScale);
};

} // namespace scene
