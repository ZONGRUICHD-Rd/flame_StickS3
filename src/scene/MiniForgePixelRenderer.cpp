#include "MiniForgePixelRenderer.h"
#include "MiniForgeScene.h"
#include "../config.h"
#include "../flame/FlameEngine.h"
#include "../render/PixelColorMapper.h"
#include "../render/PixelGeometry.h"
#include <math.h>
#include <stdlib.h>

namespace scene {

namespace {

inline float clampf(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

// 与 MiniForgeScene 保持一致的世界坐标基准（240x135 横屏）
constexpr float kAnvilFaceY       = 94.0f;
constexpr float kWorkpieceTopY    = 88.0f;
constexpr float kWorkpieceCenterX = 122.0f;
constexpr float kHammerPivotX     = 196.0f;
constexpr float kHammerPivotY     = 84.0f;
constexpr float kHammerArmLen     = 74.0f;
constexpr float kWindupAngleRad   = 1.32f;

} // namespace

MiniForgePixelPalette MiniForgePixelPalette::make(bool byteSwap) {
    MiniForgePixelPalette p{};
    auto pk = [byteSwap](uint8_t r, uint8_t g, uint8_t b) -> uint16_t {
        return render::PixelPalette::pack(r, g, b, byteSwap);
    };

    // 1. 铁砧：冷硬工业锻铁 5 阶 + 炭火局部暖反光
    p.anvilShadow     = pk(18,  20,  26);
    p.anvilDark       = pk(34,  38,  46);
    p.anvilBase       = pk(56,  62,  74);
    p.anvilLight      = pk(84,  92,  106);
    p.anvilHighlight  = pk(142, 150, 166);
    p.anvilWarmMid    = pk(106, 46,  24);
    p.anvilWarmBot    = pk(178, 66,  22);

    // 2. 工件：6 阶离散高温金属色阶（严格对应 MetalThermalModel）
    p.coldMetal       = pk(54,  58,  68);
    p.darkRed         = pk(128, 24,  18);
    p.redHot          = pk(206, 42,  16);
    p.orangeHot       = pk(248, 108, 22);
    p.yellowHot       = pk(255, 198, 56);
    p.hotHighlight    = pk(255, 246, 188);

    // 3. 炭火与余烬
    p.coalDark        = pk(18,  15,  16);
    p.coalBase        = pk(38,  32,  32);
    p.coalAsh         = pk(76,  72,  72);
    p.emberRed        = pk(146, 28,  12);
    p.emberOrange     = pk(234, 88,  16);
    p.emberHot        = pk(255, 184, 54);

    // 4. 铁锤（冷锻钢 + 独立温润木柄）
    p.hammerShadow    = pk(30,  34,  42);
    p.hammerMetal     = pk(68,  76,  90);
    p.hammerHighlight = pk(138, 148, 166);
    p.handleDark      = pk(68,  40,  22);
    p.handleBase      = pk(114, 72,  40);
    p.handleLight     = pk(154, 104, 62);

    // 5. 暗色工业炉膛环境与克制烟气
    p.backgroundDark  = pk(7,   7,   10);
    p.hearthShadow    = pk(16,  14,  18);
    p.hearthWall      = pk(28,  24,  28);
    p.glowFar         = pk(24,  13,  12);
    p.glowMid         = pk(52,  22,  12);
    p.glowNear        = pk(96,  40,  14);
    p.smokeDark       = pk(32,  34,  40);
    p.smokeLight      = pk(58,  60,  68);

    // 6. 熔融火花（高能黄白核 -> 亮橙 -> 深红暗边）
    p.sparkHot        = pk(255, 248, 204);
    p.sparkBright     = pk(255, 196, 62);
    p.sparkOrange     = pk(238, 92,  20);
    p.sparkDim        = pk(138, 32,  14);

    p.flame5          = render::PixelPalette::makeWarmFlame5(byteSwap);
    return p;
}

MiniForgePixelRenderer::AnvilGeomCache& MiniForgePixelRenderer::anvilCache() {
    static AnvilGeomCache sCache{};
    return sCache;
}

void MiniForgePixelRenderer::ensureAnvilCache(uint8_t scale) {
    AnvilGeomCache& g = anvilCache();
    if (g.valid && g.scale == scale) {
        return;
    }
    const float inv = 1.0f / static_cast<float>(scale);
    g.valid     = true;
    g.scale     = scale;
    g.hornTipX  = static_cast<int16_t>(lroundf(54.0f  * inv));
    g.faceL     = static_cast<int16_t>(lroundf(84.0f  * inv));
    g.faceR     = static_cast<int16_t>(lroundf(166.0f * inv));
    g.heelR     = static_cast<int16_t>(lroundf(178.0f * inv));
    g.faceTopY  = static_cast<int16_t>(lroundf(94.0f  * inv));
    g.faceBotY  = static_cast<int16_t>(lroundf(100.0f * inv));
    g.waistL    = static_cast<int16_t>(lroundf(96.0f  * inv));
    g.waistR    = static_cast<int16_t>(lroundf(150.0f * inv));
    g.waistBotY = static_cast<int16_t>(lroundf(111.0f * inv));
    g.baseL     = static_cast<int16_t>(lroundf(79.0f  * inv));
    g.baseR     = static_cast<int16_t>(lroundf(167.0f * inv));
    g.baseBotY  = static_cast<int16_t>(lroundf(119.0f * inv));
}

uint16_t MiniForgePixelRenderer::mapMetalTemp(const MiniForgePixelPalette& pal, float temp) {
    const float t = clampf(temp, 0.0f, 1.0f);
    if (t < 0.24f) return pal.coldMetal;
    if (t < 0.42f) return pal.darkRed;
    if (t < 0.60f) return pal.redHot;
    if (t < 0.77f) return pal.orangeHot;
    if (t < 0.91f) return pal.yellowHot;
    return pal.hotHighlight;
}

uint16_t MiniForgePixelRenderer::mapSparkColor(const MiniForgePixelPalette& pal,
                                               float lifeRatio,
                                               float brightness,
                                               bool highEnergy) {
    const float energy = clampf(lifeRatio * brightness, 0.0f, 1.0f);
    if (highEnergy && energy > 0.68f) return pal.sparkHot;
    if (energy > 0.56f) return pal.sparkBright;
    if (energy > 0.28f) return pal.sparkOrange;
    return pal.sparkDim;
}

void MiniForgePixelRenderer::drawBackgroundAndHearth(render::PixelCanvas& pt,
                                                     const MiniForgePixelPalette& pal,
                                                     const MiniForgeScene& scene,
                                                     float invScale,
                                                     uint8_t scale) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    pt.clear(pal.backgroundDark);

    // 1. 暗色工业炉膛背景层次（低对比度错落暗砖，绝不抢夺铁砧与红热工件视觉重心）
    const int32_t brickW = (pw >= 100) ? 12 : 8;
    const int32_t brickH = (ph >= 60)  ? 6  : 4;
    const int32_t wallY0 = (ph * 36) / 68;
    const int32_t troughY = static_cast<int32_t>(lroundf(119.0f * invScale));

    for (int32_t by = wallY0, r = 0; by < troughY; by += brickH, ++r) {
        const int32_t xOff = ((r & 1) != 0) ? (brickW / 2) : 0;
        for (int32_t bx = -xOff; bx < pw; bx += brickW) {
            const int32_t distC = abs((bx + brickW / 2) - pw / 2);
            if (distC > (pw * 42) / 100) continue;
            pt.fillRect(bx + 1, by + 1, brickW - 2, brickH - 2,
                        (distC < (pw * 24) / 100) ? pal.hearthWall : pal.hearthShadow);
        }
    }

    // 2. 由真实炭床温度与工件热态驱动的克制炉膛暖晕（2x2 像素棋盘格，无全屏模糊渐变）
    const float heatAmp = clampf(scene.bedGlowLevel_ * 0.78f +
                                 scene.thermalModel_.coreTemperature() * 0.28f +
                                 scene.impactLightBoost_ * 0.85f,
                                 0.0f, 1.15f);
    if (heatAmp > 0.06f) {
        const float gx = kWorkpieceCenterX * invScale;
        const float gy = 114.0f * invScale;
        const float maxR = (26.0f + heatAmp * 16.0f) * (2.0f / static_cast<float>(scale));
        render::PixelColorMapper::drawPixelWarmGlow(pt, gx, gy, maxR, heatAmp,
                                                    pal.glowFar, pal.glowMid, pal.glowNear);
    }

    // 3. 底部开放式耐火炉槽底壳与厚实铸铁槽缘
    const int32_t tL = static_cast<int32_t>(lroundf(34.0f * invScale));
    const int32_t tR = static_cast<int32_t>(lroundf(206.0f * invScale));
    if (troughY < ph) {
        pt.fillRect(tL, troughY, tR - tL, ph - troughY, pal.hearthShadow);
        pt.drawHLine(tL, troughY, tR - tL, pal.anvilDark);
        pt.drawVLine(tL, troughY, ph - troughY, pal.anvilShadow);
        pt.drawVLine(tR - 1, troughY, ph - troughY, pal.anvilShadow);
    }
}

void MiniForgePixelRenderer::drawCoalBed(render::PixelCanvas& pt,
                                         const MiniForgePixelPalette& pal,
                                         const MiniForgeScene& scene,
                                         float invScale) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());

    // 直接消费 ForgeFuelModel 的 18 块独立炭块（不规则厚重像素块，随生命周期从炽热 -> 暗红余烬 -> 灰烬演化）
    for (size_t i = 0; i < ForgeFuelModel::kCoalCount; ++i) {
        const ForgeCoalState& c = scene.fuelModel_.coal(i);
        const int32_t cx = static_cast<int32_t>(lroundf(c.x * invScale));
        const int32_t cy = static_cast<int32_t>(lroundf(c.y * invScale));
        const int32_t rx = (c.rx * invScale >= 2.0f) ? static_cast<int32_t>(lroundf(c.rx * invScale)) : 2;
        const int32_t ry = (c.ry * invScale >= 1.5f) ? static_cast<int32_t>(lroundf(c.ry * invScale)) : 2;

        // 1. 下缘余烬热缝（依据 emberLevel 与 temperature 映射到 3 阶余烬色）
        const float glow = clampf(c.emberLevel * (0.45f + 0.55f * c.temperature), 0.0f, 1.0f);
        uint16_t emberCol = pal.coalDark;
        if (glow > 0.68f) {
            emberCol = pal.emberHot;
        } else if (glow > 0.36f) {
            emberCol = pal.emberOrange;
        } else if (glow > 0.08f) {
            emberCol = pal.emberRed;
        }

        if (glow > 0.08f) {
            pt.drawHLine(cx - rx, cy + ry, rx * 2 + 1, emberCol);
            pt.drawHLine(cx - rx + 1, cy + ry - 1, rx * 2 - 1, (glow > 0.55f) ? pal.emberOrange : pal.emberRed);
        }

        // 2. 不规则多面体炭块主体（利用固定种子制造左右不对称棱角与台阶，绝非规则红方块）
        const int32_t peakOff = ((c.seed & 1u) != 0u) ? 1 : -1;
        const uint16_t crustCol = (c.ashProgress > 0.58f) ? pal.coalAsh
                                : ((c.charProgress < 0.35f) ? pal.coalBase : pal.coalDark);

        for (int32_t dy = -ry; dy <= ry - 1; ++dy) {
            const int32_t py = cy + dy;
            if (py < 0 || py >= ph) continue;
            const float normY = static_cast<float>(dy) / static_cast<float>(ry > 0 ? ry : 1);
            const int32_t span = static_cast<int32_t>(lroundf(static_cast<float>(rx) * (1.0f - 0.38f * normY * normY)));
            const int32_t shift = (dy < 0) ? peakOff : 0;
            for (int32_t dx = -span; dx <= span; ++dx) {
                const int32_t px = cx + dx + shift;
                if (px < 0 || px >= pw) continue;
                // 顶部边缘轻微亮灰或暗影棱面
                if (dy == -ry) {
                    pt.putPixel(px, py, (c.ashProgress > 0.35f) ? pal.coalAsh : pal.coalBase);
                } else {
                    pt.putPixel(px, py, crustCol);
                }
            }
        }

        // 3. 炭化裂纹内的局部炽热余烬像素（固定种子，无随机闪烁）
        if (c.charProgress > 0.35f && glow > 0.14f) {
            const uint16_t crackCol = (glow > 0.62f) ? pal.emberHot : ((glow > 0.32f) ? pal.emberOrange : pal.emberRed);
            const int32_t cDir = ((c.seed & 2u) != 0u) ? 1 : -1;
            pt.putPixel(cx, cy, crackCol);
            pt.putPixel(cx + cDir, cy + 1, (glow > 0.45f) ? pal.emberOrange : pal.emberRed);
        }
    }
}

void MiniForgePixelRenderer::drawAnvil(render::PixelCanvas& pt,
                                       const MiniForgePixelPalette& pal,
                                       const MiniForgeScene& scene,
                                       const AnvilGeomCache& g,
                                       int32_t ox,
                                       int32_t oy) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float bedGlow  = clampf(scene.bedGlowLevel_, 0.0f, 1.0f);
    const float workTemp = clampf(scene.thermalModel_.coreTemperature(), 0.0f, 1.0f);

    // 1. 两侧稳固铸铁短支架（坐落于炉膛上方）
    const int32_t legTopY = g.baseBotY - 1 + oy;
    const int32_t legBotY = ph - 1;
    const int32_t legSpan = (legBotY > legTopY) ? (legBotY - legTopY) : 1;
    for (int32_t py = legTopY; py <= legBotY; ++py) {
        if (py < 0 || py >= ph) continue;
        const float u = static_cast<float>(py - legTopY) / static_cast<float>(legSpan);
        const int32_t lx = g.baseL + 2 + ox - static_cast<int32_t>(lroundf(u * 10.0f));
        const int32_t rx = g.baseR - 4 + ox + static_cast<int32_t>(lroundf(u * 10.0f));
        pt.drawHLine(lx, py, 4, pal.anvilShadow);
        pt.putPixel(lx + 1, py, pal.anvilDark);
        pt.drawHLine(rx, py, 4, pal.anvilShadow);
        pt.putPixel(rx + 2, py, pal.anvilDark);
    }

    // 2. 左侧圆锥铁砧角（Horn：清晰像素台阶斜面 + 银灰顶棱 + 炭火底暖反光）
    const int32_t hornL = g.hornTipX + ox;
    const int32_t faceL = g.faceL + ox;
    const int32_t hornW = (faceL > hornL) ? (faceL - hornL) : 1;
    for (int32_t px = hornL; px < faceL; ++px) {
        if (px < 0 || px >= pw) continue;
        const float u = static_cast<float>(px - hornL) / static_cast<float>(hornW); // 0=尖端, 1=接砧面
        const int32_t yTop = g.faceTopY + oy + static_cast<int32_t>(lroundf((1.0f - u) * 1.6f));
        const int32_t yBot = g.faceTopY + oy + 1 + static_cast<int32_t>(lroundf(u * static_cast<float>(g.faceBotY - g.faceTopY)));
        for (int32_t py = yTop; py <= yBot; ++py) {
            if (py < 0 || py >= ph) continue;
            if (py == yTop) {
                pt.putPixel(px, py, pal.anvilHighlight);
            } else if (py == yBot) {
                pt.putPixel(px, py, (bedGlow > 0.25f) ? pal.anvilWarmMid : pal.anvilDark);
            } else if (py == yTop + 1) {
                pt.putPixel(px, py, pal.anvilLight);
            } else {
                pt.putPixel(px, py, pal.anvilBase);
            }
        }
    }

    // 3. 厚实平砧面（Face）与右侧砧跟（Heel）
    const int32_t faceR  = g.faceR + ox;
    const int32_t heelR  = g.heelR + ox;
    const int32_t fTopY  = g.faceTopY + oy;
    const int32_t fBotY  = g.faceBotY + oy;
    const int32_t faceH  = (fBotY > fTopY) ? (fBotY - fTopY) : 2;

    pt.fillRect(faceL, fTopY, faceR - faceL, faceH, pal.anvilBase);
    pt.drawHLine(faceL, fTopY + 1, faceR - faceL, pal.anvilLight);
    pt.drawHLine(faceL, fTopY,     faceR - faceL, pal.anvilHighlight);
    pt.drawHLine(faceL, fBotY,     faceR - faceL, pal.anvilShadow);

    // 砧面少量克制使用磨损痕迹（固定位置 2 处 1px 浅刻痕，非随机噪点）
    pt.putPixel(faceL + 6,  fTopY, pal.anvilBase);
    pt.putPixel(faceR - 10, fTopY, pal.anvilBase);

    // 高温工件在砧面上投射的局部暖色反光（紧贴工件下方）
    if (workTemp > 0.28f || scene.workpiece_.impactFlash > 0.08f) {
        const float inv = 1.0f / static_cast<float>(g.scale);
        const int32_t wL = static_cast<int32_t>(lroundf(scene.deformModel_.leftX() * inv)) + ox - 2;
        const int32_t wR = static_cast<int32_t>(lroundf(scene.deformModel_.rightX() * inv)) + ox + 2;
        const int32_t clL = (wL > faceL) ? wL : faceL;
        const int32_t clR = (wR < faceR - 1) ? wR : (faceR - 1);
        const uint16_t reflCol = (workTemp > 0.62f || scene.workpiece_.impactFlash > 0.25f)
                                     ? pal.anvilWarmBot
                                     : pal.anvilWarmMid;
        if (clR > clL) {
            pt.drawHLine(clL, fTopY, clR - clL, reflCol);
        }
    }

    // 右侧砧跟与方孔凹槽（Hardy hole）
    const int32_t heelW = (heelR > faceR) ? (heelR - faceR) : 2;
    for (int32_t dx = 0; dx < heelW; ++dx) {
        const int32_t px = faceR + dx;
        const float u = static_cast<float>(dx) / static_cast<float>(heelW);
        const int32_t hBot = fBotY - static_cast<int32_t>(lroundf(u * static_cast<float>(faceH - 1)));
        pt.drawVLine(px, fTopY, (hBot >= fTopY) ? (hBot - fTopY + 1) : 1, pal.anvilBase);
        pt.putPixel(px, fTopY, pal.anvilLight);
    }
    // 砧跟方孔阴影
    pt.fillRect(faceR - 3, fTopY + 1, 2, 1, pal.anvilShadow);

    // 4. 收腰砧身（Waist：明确的前后平面与两侧倒角暗面 + 底部受炭火烘照暖反光）
    const int32_t waistL = g.waistL + ox;
    const int32_t waistR = g.waistR + ox;
    const int32_t wTopY  = fBotY + 1;
    const int32_t wBotY  = g.waistBotY + oy;
    const int32_t waistH = (wBotY >= wTopY) ? (wBotY - wTopY + 1) : 2;

    pt.fillRect(waistL, wTopY, waistR - waistL, waistH, pal.anvilBase);
    // 左右收腰侧影面（立体金属折面）
    pt.fillRect(waistL, wTopY, 4, waistH, pal.anvilDark);
    pt.fillRect(waistR - 4, wTopY, 4, waistH, pal.anvilDark);
    pt.drawVLine(waistL, wTopY, waistH, pal.anvilShadow);
    pt.drawVLine(waistR - 1, wTopY, waistH, pal.anvilShadow);
    // 顶部砧面下沿阴影折角
    pt.drawHLine(waistL - 2, wTopY, (waistR - waistL) + 4, pal.anvilShadow);
    // 砧身中下部炭火暖反光
    if (bedGlow > 0.15f && waistH >= 3) {
        pt.fillRect(waistL + 4, wBotY - 1, (waistR - waistL) - 8, 2,
                    (bedGlow > 0.55f) ? pal.anvilWarmMid : pal.anvilDark);
    }

    // 5. 宽厚双层铁砧底座（Base）
    const int32_t baseL = g.baseL + ox;
    const int32_t baseR = g.baseR + ox;
    const int32_t bTopY = wBotY;
    const int32_t bBotY = g.baseBotY + oy;
    const int32_t baseH = (bBotY >= bTopY) ? (bBotY - bTopY + 1) : 2;

    pt.fillRect(baseL + 3, bTopY, (baseR - baseL) - 6, 2, pal.anvilBase);
    pt.drawHLine(baseL + 3, bTopY, (baseR - baseL) - 6, pal.anvilLight);
    pt.fillRect(baseL, bTopY + 2, baseR - baseL, (baseH > 2) ? (baseH - 2) : 1, pal.anvilDark);
    pt.drawVLine(baseL, bTopY + 2, (baseH > 2) ? (baseH - 2) : 1, pal.anvilShadow);
    pt.drawVLine(baseR - 1, bTopY + 2, (baseH > 2) ? (baseH - 2) : 1, pal.anvilShadow);

    // 底座底缘炭火强暖反光（随余烬与火焰亮度实时联动）
    if (bedGlow > 0.12f) {
        pt.drawHLine(baseL + 1, bBotY, (baseR - baseL) - 2,
                     (bedGlow > 0.45f) ? pal.anvilWarmBot : pal.anvilWarmMid);
    } else {
        pt.drawHLine(baseL + 1, bBotY, (baseR - baseL) - 2, pal.anvilShadow);
    }
}

void MiniForgePixelRenderer::drawWorkpiece(render::PixelCanvas& pt,
                                           const MiniForgePixelPalette& pal,
                                           const MiniForgeScene& scene,
                                           float invScale,
                                           int32_t ox,
                                           int32_t oy) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   scaleF = 1.0f / invScale;
    const float   hitCenterX = kWorkpieceCenterX + scene.workpiece_.strikeOffsetX;

    // 直接消费 WorkpieceDeformationModel 缓存边界（保持永久塑性延展与变薄几何）
    const float   wLeftWorld  = scene.deformModel_.leftX();
    const float   wRightWorld = scene.deformModel_.rightX();
    const int32_t pxMin = static_cast<int32_t>(lroundf(wLeftWorld * invScale));
    const int32_t pxMax = static_cast<int32_t>(lroundf(wRightWorld * invScale));
    const int32_t yBot  = static_cast<int32_t>(lroundf(kAnvilFaceY * invScale)) + oy;

    for (int32_t px = pxMin; px <= pxMax; ++px) {
        const int32_t drawX = px + ox;
        if (drawX < 0 || drawX >= pw) continue;

        const float worldX = (static_cast<float>(px) + 0.5f) * scaleF;
        const float u = clampf(scene.deformModel_.worldXToU(worldX), 0.0f, 1.0f);

        // 采样真实空间形变厚度 + 永久锤痕微凹与明暗 + 短暂弹性下压
        const float localThickPx = scene.deformModel_.sampleLocalThicknessAtU(u);
        float markIndent = 0.0f, markShade = 0.0f;
        scene.deformModel_.sampleHammerMarkEffectAtU(u, markIndent, markShade);

        const float dHit = fabsf(worldX - hitCenterX) / 13.0f;
        const float hitW = (dHit < 1.0f) ? (1.0f - dHit * dHit) : 0.0f;
        const float elasticDrop = scene.workpiece_.indentDepth * hitW * 0.75f;

        // 两端自然微倒角收圆，避免生硬矩形端点
        float edgeBevel = 0.0f;
        if (px == pxMin || px == pxMax) {
            edgeBevel = 1.8f;
        }

        const float effThickWorld = clampf(localThickPx - markIndent - elasticDrop - edgeBevel, 2.2f, 9.2f);
        const int32_t colH = (static_cast<int32_t>(lroundf(effThickWorld * invScale)) >= 2)
                                 ? static_cast<int32_t>(lroundf(effThickWorld * invScale))
                                 : 2;
        const int32_t yTop = yBot - colH;

        const float flashW = scene.thermalModel_.sampleImpactFlashAt(u);

        // 逐像素纵向采样 MetalThermalModel(u, v)：形成自然空间温度等高块（中心最热 -> 边缘渐冷）
        for (int32_t py = yTop; py < yBot; ++py) {
            if (py < 0 || py >= ph) continue;
            const float v = (colH > 1)
                                ? clampf(static_cast<float>(py - yTop) / static_cast<float>(colH - 1), 0.0f, 1.0f)
                                : 0.5f;

            const float baseT = scene.thermalModel_.sampleTemperature(u, v);
            const float flashBoost = flashW * (0.12f + baseT * 0.24f);
            const float coolContrast = clampf(1.25f - baseT * 0.65f, 0.55f, 1.20f);
            const float topLift = (py == yTop) ? 0.07f : ((py == yBot - 1) ? -0.06f : 0.0f);

            const float effT = clampf(baseT + flashBoost + markShade * coolContrast + topLift, 0.0f, 1.0f);
            uint16_t col = mapMetalTemp(pal, effT);

            // 冷却态时突出顶缘金属高光与锤痕层次，不变成扁平纯灰条
            if (effT < 0.24f && py == yTop && markIndent < 0.35f) {
                col = pal.anvilLight;
            }
            pt.putPixel(drawX, py, col);
        }
    }
}

void MiniForgePixelRenderer::drawImpactLocalGlow(render::PixelCanvas& pt,
                                                 const MiniForgePixelPalette& pal,
                                                 const MiniForgeScene& scene,
                                                 float invScale,
                                                 int32_t ox,
                                                 int32_t oy) {
    if (scene.workpiece_.impactFlash <= 0.04f) {
        return;
    }

    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   scaleF = 1.0f / invScale;
    const float   hitX = kWorkpieceCenterX + scene.workpiece_.strikeOffsetX;
    const float   f    = scene.workpiece_.impactFlash;
    const int32_t halfSpan = static_cast<int32_t>(lroundf((7.0f + f * 6.0f) * invScale));
    const int32_t hitPx = static_cast<int32_t>(lroundf(hitX * invScale));
    const int32_t leftBound  = static_cast<int32_t>(lroundf(scene.deformModel_.leftX() * invScale));
    const int32_t rightBound = static_cast<int32_t>(lroundf(scene.deformModel_.rightX() * invScale));

    // 紧贴工件实际形变顶面的接触闪光像素弧
    for (int32_t px = hitPx - halfSpan; px <= hitPx + halfSpan; ++px) {
        if (px < leftBound || px > rightBound) continue;
        const int32_t drawX = px + ox;
        if (drawX < 0 || drawX >= pw) continue;

        const float dist = fabsf(static_cast<float>(px - hitPx)) / static_cast<float>(halfSpan > 0 ? halfSpan : 1);
        if (dist >= 1.0f) continue;

        const float worldX = (static_cast<float>(px) + 0.5f) * scaleF;
        const float dHit = fabsf(worldX - hitX) / 13.0f;
        const float hitW = (dHit < 1.0f) ? (1.0f - dHit * dHit) : 0.0f;
        const float elasticDrop = scene.workpiece_.indentDepth * hitW * 0.75f;
        const int32_t ySurf = static_cast<int32_t>(lroundf((scene.deformModel_.sampleTopYAtX(worldX) + elasticDrop) * invScale)) + oy;

        const float w = (1.0f - dist * dist) * f;
        if (ySurf >= 0 && ySurf < ph) {
            pt.putPixel(drawX, ySurf, (w > 0.45f) ? pal.hotHighlight : pal.yellowHot);
        }
        if (w > 0.35f && ySurf - 1 >= 0 && ySurf - 1 < ph) {
            pt.putPixel(drawX, ySurf - 1, pal.orangeHot);
        }
    }
}

void MiniForgePixelRenderer::drawHammer(render::PixelCanvas& pt,
                                        const MiniForgePixelPalette& pal,
                                        const MiniForgeScene& scene,
                                        float invScale,
                                        int32_t ox,
                                        int32_t oy) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   scaleF = 1.0f / invScale;

    // 1. 高速下砸阶段的克制像素圆弧速度线
    if (scene.hammer_.state == HammerState::DOWNSTROKE && scene.hammer_.downstrokeProgress > 0.35f) {
        const float streakAlpha = clampf((scene.hammer_.downstrokeProgress - 0.35f) / 0.65f, 0.0f, 1.0f);
        const float tailSpan = 0.22f + 0.34f * streakAlpha;
        const float aStart   = scene.hammer_.angleRad + 0.04f;
        const float aEnd     = clampf(scene.hammer_.angleRad + tailSpan, aStart, kWindupAngleRad);
        const int   segs     = 4;
        for (int s = 0; s < segs; ++s) {
            const float th0 = lerpf(aStart, aEnd, static_cast<float>(s) / static_cast<float>(segs));
            const float th1 = lerpf(aStart, aEnd, static_cast<float>(s + 1) / static_cast<float>(segs));
            const float rOut = kHammerArmLen + 6.0f;
            const int32_t x0 = static_cast<int32_t>(lroundf((kHammerPivotX - rOut * cosf(th0)) * invScale)) + ox;
            const int32_t y0 = static_cast<int32_t>(lroundf((kHammerPivotY - rOut * sinf(th0)) * invScale)) + oy;
            const int32_t x1 = static_cast<int32_t>(lroundf((kHammerPivotX - rOut * cosf(th1)) * invScale)) + ox;
            const int32_t y1 = static_cast<int32_t>(lroundf((kHammerPivotY - rOut * sinf(th1)) * invScale)) + oy;
            render::PixelGeometry::drawLine(pt, x0, y0, x1, y1,
                                            (s < 2) ? pal.smokeLight : pal.smokeDark);
        }
    }

    // 2. 逆旋转局部空间像素光栅化（确保任意挥锤角度下锤头与木柄边缘锐利无缝隙）
    const float cx = scene.hammer_.headX + static_cast<float>(ox) * scaleF;
    const float cy = scene.hammer_.headY + static_cast<float>(oy) * scaleF;
    const float cosA = cosf(scene.hammer_.angleRad);
    const float sinA = sinf(scene.hammer_.angleRad);

    const float proximity = clampf(1.0f - (kWorkpieceTopY - scene.hammer_.headY) / 64.0f, 0.0f, 1.0f);
    const float warmRefl  = clampf(scene.bedGlowLevel_ * 0.35f +
                                   proximity * scene.thermalModel_.coreTemperature() * 0.78f +
                                   scene.workpiece_.impactFlash * 0.48f,
                                   0.0f, 1.0f);
    const uint16_t faceCol = (warmRefl > 0.65f) ? pal.orangeHot
                           : ((warmRefl > 0.32f) ? pal.anvilWarmBot : pal.hammerHighlight);

    // 计算旋转后刚体（锤头 + 木柄）的保守包围盒
    const float cornersX[4] = { -15.0f, 85.0f, 85.0f, -15.0f };
    const float cornersY[4] = { -20.0f, -20.0f, 2.0f, 2.0f };
    float minWx = cx, maxWx = cx, minWy = cy, maxWy = cy;
    for (int i = 0; i < 4; ++i) {
        const float wx = cx + cornersX[i] * cosA - cornersY[i] * sinA;
        const float wy = cy + cornersX[i] * sinA + cornersY[i] * cosA;
        if (wx < minWx) minWx = wx;
        if (wx > maxWx) maxWx = wx;
        if (wy < minWy) minWy = wy;
        if (wy > maxWy) maxWy = wy;
    }

    const int32_t xStart = static_cast<int32_t>(floorf(minWx * invScale));
    const int32_t xEnd   = static_cast<int32_t>(ceilf (maxWx * invScale));
    const int32_t yStart = static_cast<int32_t>(floorf(minWy * invScale));
    const int32_t yEnd   = static_cast<int32_t>(ceilf (maxWy * invScale));

    for (int32_t py = yStart; py <= yEnd; ++py) {
        if (py < 0 || py >= ph) continue;
        const float wy = (static_cast<float>(py) + 0.5f) * scaleF - cy;

        for (int32_t px = xStart; px <= xEnd; ++px) {
            if (px < 0 || px >= pw) continue;
            const float wx = (static_cast<float>(px) + 0.5f) * scaleF - cx;

            // 逆旋转至锤头本地坐标（底面打击面 ly=0，锤头 lx=[-13..13], ly=[-18..0]，木柄 lx=[7..84], ly=[-12..-6]）
            const float lx =  wx * cosA + wy * sinA;
            const float ly = -wx * sinA + wy * cosA;

            // 优先判断厚重锻钢锤头（带顶冠收角与侧面折面体积）
            if (lx >= -13.0f && lx <= 13.0f && ly >= -18.5f && ly <= 0.4f) {
                const bool topBevelClip = (ly < -16.0f && fabsf(lx) > 10.8f);
                if (!topBevelClip) {
                    if (ly >= -2.2f) {
                        pt.putPixel(px, py, faceCol);
                    } else if (ly <= -15.5f) {
                        pt.putPixel(px, py, pal.hammerHighlight);
                    } else if (lx <= -8.8f || lx >= 8.8f) {
                        pt.putPixel(px, py, pal.hammerShadow);
                    } else if (lx >= -4.5f && lx <= 3.5f && ly <= -6.0f) {
                        pt.putPixel(px, py, pal.hammerHighlight);
                    } else {
                        pt.putPixel(px, py, pal.hammerMetal);
                    }
                    continue;
                }
            }

            // 木柄与铁箍（独立木质色阶）
            if (lx >= 6.5f && lx <= 84.0f && ly >= -12.0f && ly <= -5.6f) {
                if (lx <= 13.5f) {
                    pt.putPixel(px, py, (ly <= -10.0f) ? pal.hammerMetal : pal.hammerShadow);
                } else if (ly <= -9.8f) {
                    pt.putPixel(px, py, pal.handleLight);
                } else if (ly >= -7.4f) {
                    pt.putPixel(px, py, pal.handleDark);
                } else {
                    pt.putPixel(px, py, pal.handleBase);
                }
            }
        }
    }
}

void MiniForgePixelRenderer::drawForgeSparks(render::PixelCanvas& pt,
                                             const MiniForgePixelPalette& pal,
                                             const MiniForgeScene& scene,
                                             float invScale) {
    // 严格保护现有火花物理、数量、抛物线节奏、尺寸差异与双层亮度，仅做原生像素颗粒表达
    for (size_t i = 0; i < MiniForgeScene::kMaxForgeSparks; ++i) {
        const ForgeSpark& s = scene.sparks_[i];
        if (!s.active || s.maxLifeMs == 0u) continue;

        const float rawAge    = static_cast<float>(s.lifeMs) / static_cast<float>(s.maxLifeMs);
        const float lifeRatio = clampf(1.0f - rawAge * s.coolRateMul, 0.0f, 1.0f);
        if (lifeRatio <= 0.01f) continue;

        const int32_t x0 = static_cast<int32_t>(lroundf(s.x * invScale));
        const int32_t y0 = static_cast<int32_t>(lroundf(s.y * invScale));

        const uint16_t outerCol = mapSparkColor(pal, lifeRatio * 0.78f, s.brightness * 0.72f, false);
        const uint16_t coreCol  = mapSparkColor(pal, lifeRatio, s.brightness, s.highEnergyCore);

        // 高速颗粒保留克制 1px 暗尾
        if (s.hasTrail && lifeRatio > 0.28f) {
            const int32_t tx = static_cast<int32_t>(lroundf(s.prevX * invScale));
            const int32_t ty = static_cast<int32_t>(lroundf(s.prevY * invScale));
            if (tx != x0 || ty != y0) {
                pt.putPixel(tx, ty, pal.sparkDim);
            }
        }

        if (s.shapeKind == 1u && lifeRatio > 0.20f) {
            // 形态 B：沿运动方向微拉长的熔融像素颗粒
            const float vLen = sqrtf(s.vx * s.vx + s.vy * s.vy);
            if (vLen > 8.0f) {
                const int32_t bx = static_cast<int32_t>(lroundf((s.x - (s.vx / vLen) * 2.4f) * invScale));
                const int32_t by = static_cast<int32_t>(lroundf((s.y - (s.vy / vLen) * 2.4f) * invScale));
                pt.putPixel(bx, by, outerCol);
            }
            pt.putPixel(x0, y0, coreCol);
        } else if (s.shapeKind == 2u && s.size >= 2u && lifeRatio > 0.24f) {
            // 形态 C：带不规则微凸像素的熔融团块（高亮核 + 暗橙边）
            const int32_t ox = ((s.variationSeed & 1u) != 0u) ? 1 : -1;
            const int32_t oy = ((s.variationSeed & 2u) != 0u) ? 1 : -1;
            pt.putPixel(x0 + ox, y0,      outerCol);
            pt.putPixel(x0,      y0 + oy, outerCol);
            pt.putPixel(x0,      y0,      coreCol);
        } else {
            // 形态 A：紧凑熔融颗粒（区分 2px 亮核暗边大颗粒 与 1px 锐利小颗粒）
            if (s.size >= 2u && lifeRatio > 0.34f) {
                pt.putPixel(x0 + 1, y0,     outerCol);
                pt.putPixel(x0,     y0 + 1, outerCol);
                pt.putPixel(x0,     y0,     coreCol);
            } else {
                pt.putPixel(x0, y0, coreCol);
            }
        }
    }
}

void MiniForgePixelRenderer::render(render::PixelCanvas& pt,
                                    uint16_t* dstBuf,
                                    uint16_t dstW,
                                    uint16_t dstH,
                                    uint8_t scale,
                                    bool byteSwap,
                                    const flame::FlameEngine& engine,
                                    const MiniForgeScene& scene) {
#if PIXEL_RENDER_SCALE == 3
    const uint16_t logW = 80u;
    const uint16_t logH = 45u;
    (void)scale;
    const uint8_t effScale = 3u;
#else
    const uint16_t logW = 120u;
    const uint16_t logH = 68u;
    (void)scale;
    const uint8_t effScale = 2u;
#endif

    if (!pt.configure(logW, logH, effScale)) {
        return;
    }

    ensureAnvilCache(effScale);
    const AnvilGeomCache& anvilG = anvilCache();
    const MiniForgePixelPalette pal = MiniForgePixelPalette::make(byteSwap);
    const float invScale = 1.0f / static_cast<float>(effScale);

    // 复用与 Normal Renderer 一致的撞击微震与铁砧受击下沉反馈
    int32_t shakeX = 0;
    int32_t shakeY = 0;
    if (scene.shakeTimerSec_ > 0.001f) {
        const float env   = clampf(scene.shakeTimerSec_ / 0.095f, 0.0f, 1.0f);
        const float phase = scene.shakeTimerSec_ * 145.0f;
        shakeX = static_cast<int32_t>(lroundf(sinf(phase) * scene.shakeAmpPx_ * env * 0.55f * invScale));
        shakeY = static_cast<int32_t>(lroundf(cosf(phase * 1.25f) * scene.shakeAmpPx_ * env * invScale));
    }
    const int32_t anvilOy = shakeY + static_cast<int32_t>(lroundf(scene.anvilRecoilY_ * invScale));

    // 严格按工业锻造场景前后遮挡层次绘制：
    // 1. 暗色工业炉膛背景、克制暖晕与耐火槽
    drawBackgroundAndHearth(pt, pal, scene, invScale, effScale);

    // 2. 18 块不规则炭块与余烬生命周期
    drawCoalBed(pt, pal, scene, invScale);

    // 3. 贴炭低矮紧凑炉火（直接消费 FlameEngine 唯一模拟场）
    render::PixelColorMapper::renderFlameField5(pt, engine.field(), pal.flame5);

    // 4. 厚重金属铁砧与空间温度/形变工件
    drawAnvil(pt, pal, scene, anvilG, shakeX, anvilOy);
    drawWorkpiece(pt, pal, scene, invScale, shakeX, anvilOy);

    // 5. 撞击瞬间紧贴锻面的局部热光弧
    drawImpactLocalGlow(pt, pal, scene, invScale, shakeX, anvilOy);

    // 6. 刚体半圆弧铁匠铁锤（含高速速度线）
    drawHammer(pt, pal, scene, invScale, shakeX, shakeY);

    // 7. 熔融锻造火花（最前景，严格保留现有粒子物理与重量感）
    drawForgeSparks(pt, pal, scene, invScale);

    // 8. 严格整数倍最近邻输出
    pt.presentNearest(dstBuf, dstW, dstH);
}

} // namespace scene
