#pragma once
#include <stdint.h>
#include "PixelRenderTarget.h"

namespace render {

/**
 * @brief 像素艺术专用几何绘制（独立于具体场景，零堆分配）
 *
 * 重点解决低分辨率下普通绘图造成的锯齿、断点与斜向粗细跳变问题：
 * - 整数 Bresenham 线段（规律阶梯、无断点）
 * - 法向等厚像素斜杆（支持控制宽度、明暗分带与斜向稳定厚度）
 */
class PixelGeometry {
public:
    /**
     * @brief 标准整数 Bresenham 线段（规则像素台阶、零浮点）
     */
    static void drawLine(PixelCanvas& canvas,
                         int32_t x0,
                         int32_t y0,
                         int32_t x1,
                         int32_t y1,
                         uint16_t color);

    /**
     * @brief 可控法向宽度的斜向像素杆体（支持受光亮面 / 主体 / 阴影暗面 3 阶分层）
     */
    static void drawShadedThickLine(PixelCanvas& canvas,
                                    int32_t x0,
                                    int32_t y0,
                                    int32_t x1,
                                    int32_t y1,
                                    float halfWidthPx,
                                    uint16_t colLight,
                                    uint16_t colBase,
                                    uint16_t colShadow);
};

} // namespace render
