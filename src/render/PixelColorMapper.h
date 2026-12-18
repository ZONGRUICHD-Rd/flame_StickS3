#pragma once
#include <stdint.h>
#include "PixelRenderTarget.h"
#include "PixelPalette.h"

namespace flame {
class FlameField;
}

namespace render {

/**
 * @brief 模拟数据 -> 像素艺术离散色阶映射器（只读消费模拟状态，零独立模拟）
 */
class PixelColorMapper {
public:
    /**
     * @brief 将归一化标量值 [0..1] 映射到离散色阶索引 [0..levels-1]
     */
    static uint8_t quantizeUnit(float value01, uint8_t levels);

    /**
     * @brief 从 FlameField 唯一温度场采样并量化渲染为 5 阶锐利像素火焰
     *        （在标量温度空间平滑采样，随后硬量化为 5 阶调色板，保证边缘刀锋清晰）
     */
    static void renderFlameField5(PixelCanvas& canvas,
                                  const flame::FlameField& field,
                                  const PixelPalette& flame5Pal);

    /**
     * @brief 在 PixelCanvas 上绘制 3 级 2x2 有序棋盘格像素暖晕（消除生硬大色带）
     */
    static void drawPixelWarmGlow(PixelCanvas& canvas,
                                  float centerPxX,
                                  float centerPxY,
                                  float maxRadiusPx,
                                  float power,
                                  uint16_t colFar,
                                  uint16_t colMid,
                                  uint16_t colNear);
};

} // namespace render
