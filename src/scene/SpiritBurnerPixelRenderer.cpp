#include "SpiritBurnerPixelRenderer.h"
#include "SpiritBurnerScene.h"
#include "../config.h"
#include "../flame/FlameEngine.h"
#include "../flame/FlameField.h"
#include "../render/PixelColorMapper.h"
#include "../render/PixelPalette.h"
#include <math.h>
#include <stdlib.h>

namespace scene {

namespace {

inline float clampf(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// 与 SpiritBurnerScene 保持完全一致的物理坐标基准（135x240 竖屏空间）
constexpr float   kBottleCx   = 67.5f;
constexpr int32_t kNeckTopY   = 138;
constexpr int32_t kShoulderY  = 148;
constexpr int32_t kInnerBotY  = 216;
constexpr int32_t kBottleBotY = 223;

} // namespace

SpiritBurnerPixelPalette SpiritBurnerPixelPalette::make(bool byteSwap) {
    SpiritBurnerPixelPalette p{};
    auto pk = [byteSwap](uint8_t r, uint8_t g, uint8_t b) -> uint16_t {
        return render::PixelPalette::pack(r, g, b, byteSwap);
    };

    // 1. 清爽冷暗实验室背景 + 克制冷蓝像素微晕（不抢主体，绝不让玻璃像自发光）
    p.bgDeep          = pk(5,   9,   16);
    p.glowFar         = pk(10,  18,  34);
    p.glowMid         = pk(16,  34,  62);
    p.glowNear        = pk(28,  60,  104);

    // 2. 透明玻璃色系（冷蓝灰轮廓与非连续高光，中央尽量透出背景与内部结构）
    p.glassEdgeDark   = pk(34,  52,  68);
    p.glassEdge       = pk(76,  110, 134);
    p.glassBase       = pk(16,  26,  38);
    p.glassHighlight  = pk(188, 224, 240);
    p.glassReflection = pk(126, 174, 212);
    p.glassWarmRefl   = pk(216, 198, 154);

    // 3. 酒精液体色系（与冷灰蓝玻璃明确区隔的清透青碧液体 + 弯月面亮高光）
    p.alcoholDark     = pk(14,  52,  64);
    p.alcoholBase     = pk(26,  88,  106);
    p.alcoholLight    = pk(58,  140, 158);
    p.alcoholHighlight= pk(162, 230, 240);

    // 4. 编织棉芯色系（干燥米白 / 浸润偏暗青灰 / 不可逆焦黑 / 熄灭微红余热）
    p.wickDark        = pk(62,  58,  52);
    p.wickBase        = pk(182, 174, 158);
    p.wickWet         = pk(106, 120, 118);
    p.wickCharred     = pk(26,  22,  22);
    p.wickGlow        = pk(214, 78,  34);

    // 5. 硬质金属灯芯座色系（高对比冷枪灰 4 阶，边缘比玻璃更硬朗）
    p.metalShadow     = pk(28,  32,  40);
    p.metalBase       = pk(72,  80,  94);
    p.metalLight      = pk(126, 136, 152);
    p.metalHighlight  = pk(204, 218, 232);

    // 6. 酒精灯蓝焰色系（稳定集中的实验室钴蓝 -> 青蓝 -> 冰白 -> 高温核心）
    p.flameOuter      = pk(28,  66,  196);
    p.flameBody       = pk(52,  142, 242);
    p.flameCore       = pk(162, 232, 255);
    p.flameHotspot    = pk(255, 250, 224);

    // 7. 熄灭轻烟
    p.smokeDim        = pk(38,  46,  56);
    p.smokeMid        = pk(74,  86,  100);

    return p;
}

SpiritBurnerPixelRenderer::BottleProfileCache& SpiritBurnerPixelRenderer::profileCache() {
    static BottleProfileCache sCache{};
    return sCache;
}

void SpiritBurnerPixelRenderer::ensureProfileCache(uint16_t logW,
                                                   uint16_t logH,
                                                   uint8_t scale,
                                                   const SpiritBurnerScene& scene) {
    BottleProfileCache& c = profileCache();
    if (c.valid && c.logW == logW && c.logH == logH && c.scale == scale) {
        return;
    }

    const float invScale = 1.0f / static_cast<float>(scale);
    c.valid      = true;
    c.logW       = logW;
    c.logH       = logH;
    c.scale      = scale;
    c.cxP        = kBottleCx * invScale;
    c.neckTopY   = static_cast<int16_t>(lroundf(static_cast<float>(kNeckTopY) * invScale));
    c.shoulderY  = static_cast<int16_t>(lroundf(static_cast<float>(kShoulderY) * invScale));
    c.innerBotY  = static_cast<int16_t>(lroundf(static_cast<float>(kInnerBotY) * invScale));
    c.bottleBotY = static_cast<int16_t>(lroundf(static_cast<float>(kBottleBotY) * invScale));

    const uint16_t maxH = (logH < kMaxCachedH) ? logH : kMaxCachedH;
    for (uint16_t py = 0u; py < maxH; ++py) {
        const float worldY = (static_cast<float>(py) + 0.5f) * static_cast<float>(scale);
        c.outerHalfW[py] = scene.sampleOuterHalfW(worldY) * invScale;
        c.innerHalfW[py] = scene.sampleInnerHalfW(worldY) * invScale;
    }
}

void SpiritBurnerPixelRenderer::drawBackgroundGlow(render::PixelCanvas& pt,
                                                   const SpiritBurnerPixelPalette& pal,
                                                   const SpiritBurnerScene& scene,
                                                   float invScale,
                                                   uint8_t scale) {
    pt.clear(pal.bgDeep);
    const float bgLit = clampf(scene.firelight_.intensity * scene.firelight_.flicker, 0.0f, 1.08f);
    if (bgLit <= 0.05f) {
        return;
    }
    const float gx = (kBottleCx + scene.firelight_.dirX * 12.0f) * invScale;
    const float gy = (102.0f + scene.buoyY_ * 10.0f) * invScale;
    const float maxR = (18.0f + bgLit * 10.0f) * (2.0f / static_cast<float>(scale));
    render::PixelColorMapper::drawPixelWarmGlow(pt, gx, gy, maxR, bgLit * 0.85f,
                                                pal.glowFar, pal.glowMid, pal.glowNear);
}

void SpiritBurnerPixelRenderer::drawBottleWickRope(render::PixelCanvas& pt,
                                                   const SpiritBurnerPixelPalette& pal,
                                                   const SpiritBurnerScene& scene,
                                                   float invScale) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const bool hasLiquid = (scene.alcoholLevel_ > 0.015f);

    // 沿瓶内棉绳采样 28 个步进点，绘制带编织纹理的 2px 宽棉绳（区分浸润段与干燥段）
    constexpr int32_t kSteps = 28;
    for (int32_t s = 0; s <= kSteps; ++s) {
        const float u = static_cast<float>(s) / static_cast<float>(kSteps);
        float wx = 0.0f, wy = 0.0f;
        scene.sampleRopePoint(u, wx, wy);

        const int32_t px = static_cast<int32_t>(lroundf(wx * invScale));
        const int32_t py = static_cast<int32_t>(lroundf(wy * invScale));
        if (px < 1 || px >= pw - 1 || py < 0 || py >= ph) continue;

        const size_t segIdx = static_cast<size_t>(clampf(u * static_cast<float>(SpiritBurnerScene::kWickRopeSegs - 1u),
                                                         0.0f,
                                                         static_cast<float>(SpiritBurnerScene::kWickRopeSegs - 1u)));
        const float segWet = scene.wick_.segWetness[segIdx];
        const bool submerged = hasLiquid && (wy >= scene.sampleLiquidSurfaceY(wx) - 0.5f);
        const bool braidAlt  = (((py + s) & 1) != 0);

        if (submerged) {
            // 浸在酒精中的棉绳：在液面绘制前先占位，液体绘制时再保留透出感
            pt.putPixel(px, py, braidAlt ? pal.wickWet : pal.wickDark);
            pt.putPixel(px + 1, py, pal.wickDark);
        } else if (segWet > 0.45f) {
            pt.putPixel(px, py, braidAlt ? pal.wickWet : pal.wickDark);
            pt.putPixel(px + 1, py, braidAlt ? pal.wickDark : pal.wickWet);
        } else {
            pt.putPixel(px, py, braidAlt ? pal.wickBase : pal.wickDark);
            pt.putPixel(px + 1, py, braidAlt ? pal.wickDark : pal.wickBase);
        }
    }
}

void SpiritBurnerPixelRenderer::drawAlcoholLiquid(render::PixelCanvas& pt,
                                                  const SpiritBurnerPixelPalette& pal,
                                                  const SpiritBurnerScene& scene,
                                                  const BottleProfileCache& prof,
                                                  float invScale) {
    if (scene.alcoholLevel_ <= 0.015f) {
        return;
    }

    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   scaleF = 1.0f / invScale;
    const bool    isLit  = (scene.firelight_.intensity > 0.10f);
    const float   litShiftX = prof.cxP + scene.firelight_.dirX * 6.0f * invScale;

    // 1. 填充透明酒精液体主体与阶梯状弯月面（直接消费 sampleLiquidSurfaceY）
    for (int32_t py = prof.shoulderY; py <= prof.innerBotY; ++py) {
        if (py < 0 || py >= ph || py >= static_cast<int32_t>(kMaxCachedH)) continue;
        const float ihw = prof.innerHalfW[py];
        if (ihw < 1.5f) continue;

        const int32_t xMin = static_cast<int32_t>(ceilf(prof.cxP - ihw));
        const int32_t xMax = static_cast<int32_t>(floorf(prof.cxP + ihw));

        for (int32_t px = xMin; px <= xMax; ++px) {
            if (px < 0 || px >= pw) continue;
            const float worldX = (static_cast<float>(px) + 0.5f) * scaleF;
            const float surfY  = scene.sampleLiquidSurfaceY(worldX) * invScale;
            const int32_t surfPy = static_cast<int32_t>(lroundf(surfY));
            if (py < surfPy) continue;

            const float nx = clampf((static_cast<float>(px) - prof.cxP) / ihw, -1.0f, 1.0f);
            const float absNx = fabsf(nx);
            const int32_t depth = py - surfPy;

            if (depth == 0) {
                // 弯月面表层：中央受火光照亮出现清澈高光，左右内壁接触处自然上弯
                const bool centerGlint = isLit && (fabsf(static_cast<float>(px) - litShiftX) < 3.5f);
                const bool wallMeniscus = (absNx > 0.72f);
                if (centerGlint || wallMeniscus) {
                    pt.putPixel(px, py, pal.alcoholHighlight);
                } else {
                    pt.putPixel(px, py, pal.alcoholLight);
                }
            } else if (depth == 1) {
                pt.putPixel(px, py, (absNx > 0.80f) ? pal.alcoholBase : pal.alcoholLight);
            } else if (py >= prof.innerBotY - 2 || absNx > 0.82f) {
                pt.putPixel(px, py, pal.alcoholDark);
            } else {
                // 液内轻微纵向受光层次：右侧稍暗，中央保持干净青碧酒精质感
                pt.putPixel(px, py, (nx > 0.52f) ? pal.alcoholDark : pal.alcoholBase);
            }
        }
    }

    // 2. 透出浸没在酒精中的棉绳阴影与暗纤维（位于弯月面下方至少 2px，保持弯月面在最前）
    constexpr int32_t kSubSteps = 22;
    for (int32_t s = 0; s <= kSubSteps; ++s) {
        const float u = static_cast<float>(s) / static_cast<float>(kSubSteps);
        float wx = 0.0f, wy = 0.0f;
        scene.sampleRopePoint(u, wx, wy);
        const float surfWorldY = scene.sampleLiquidSurfaceY(wx);
        if (wy < surfWorldY + 2.2f) continue;

        const int32_t px = static_cast<int32_t>(lroundf(wx * invScale));
        const int32_t py = static_cast<int32_t>(lroundf(wy * invScale));
        if (px < 1 || px >= pw - 1 || py < 0 || py >= prof.innerBotY) continue;

        pt.putPixel(px, py, (((py + s) & 1) != 0) ? pal.wickWet : pal.alcoholDark);
    }
}

void SpiritBurnerPixelRenderer::drawGlassVessel(render::PixelCanvas& pt,
                                                const SpiritBurnerPixelPalette& pal,
                                                const SpiritBurnerScene& scene,
                                                const BottleProfileCache& prof,
                                                float invScale) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const bool    isLit = (scene.firelight_.intensity > 0.12f);

    // 1. 容器底部接地阴影（极克制，帮助建立实验台接触感）
    const int32_t botY = prof.bottleBotY;
    if (botY + 1 < ph) {
        const int32_t baseSpan = static_cast<int32_t>(lroundf(prof.outerHalfW[botY > 0 ? botY - 1 : 0])) + 1;
        for (int32_t dx = -baseSpan; dx <= baseSpan; ++dx) {
            const int32_t sx = static_cast<int32_t>(lroundf(prof.cxP)) + dx;
            if (sx < 0 || sx >= pw) continue;
            if (abs(dx) == baseSpan && ((sx & 1) != 0)) continue;
            pt.putPixel(sx, botY + 1, pal.glassBase);
        }
    }

    // 2. 透明玻璃外壁、内壁厚度、厚底折射与非连续纵向高光（绝不实心涂满瓶身）
    for (int32_t py = prof.neckTopY; py <= prof.bottleBotY; ++py) {
        if (py < 0 || py >= ph || py >= static_cast<int32_t>(kMaxCachedH)) continue;
        const float ohw = prof.outerHalfW[py];
        const float ihw = prof.innerHalfW[py];
        if (ohw < 1.0f) continue;

        const int32_t outL = static_cast<int32_t>(lroundf(prof.cxP - ohw));
        const int32_t outR = static_cast<int32_t>(lroundf(prof.cxP + ohw));
        const int32_t inL  = static_cast<int32_t>(lroundf(prof.cxP - ihw));
        const int32_t inR  = static_cast<int32_t>(lroundf(prof.cxP + ihw));

        const bool isThickBase = (py > prof.innerBotY);
        const bool isShoulder  = (py >= prof.neckTopY + 1 && py <= prof.shoulderY + 5);

        if (isThickBase) {
            // 厚玻璃底座：透出深冷玻璃折射 + 底部清晰亮缘
            for (int32_t px = outL; px <= outR; ++px) {
                if (px < 0 || px >= pw) continue;
                if (px == outL || px == outR || py == prof.bottleBotY) {
                    pt.putPixel(px, py, (px < static_cast<int32_t>(prof.cxP)) ? pal.glassEdge : pal.glassEdgeDark);
                } else if (py == prof.innerBotY + 1 && abs(px - static_cast<int32_t>(prof.cxP)) < static_cast<int32_t>(ohw * 0.72f)) {
                    pt.putPixel(px, py, pal.glassEdge);
                } else {
                    pt.putPixel(px, py, pal.glassBase);
                }
            }
            continue;
        }

        // 左右玻璃壁厚（外轮廓 1px + 内壁折射 1px，中央完全保留透明背景与内部酒精/棉绳）
        if (outL >= 0 && outL < pw) {
            pt.putPixel(outL, py, pal.glassEdge);
        }
        if (outR >= 0 && outR < pw) {
            pt.putPixel(outR, py, pal.glassEdgeDark);
        }
        if (inL > outL && inL < pw) {
            pt.putPixel(inL, py, pal.glassEdgeDark);
        }
        if (inR < outR && inR >= 0) {
            pt.putPixel(inR, py, pal.glassBase);
        }

        // 左侧非连续纵向玻璃高光（肩部一小段 + 瓶身中段一小段，绝不连成整条发光边）
        const int32_t bodyH = (prof.innerBotY > prof.shoulderY) ? (prof.innerBotY - prof.shoulderY) : 1;
        const int32_t relY  = py - prof.shoulderY;

        const bool leftShoulderHi = isShoulder && (py >= prof.shoulderY - 1) && (py <= prof.shoulderY + 4);
        const bool leftBodyHi     = (relY >= (bodyH * 28) / 100) && (relY <= (bodyH * 64) / 100);
        const bool leftLowerDot   = (relY >= (bodyH * 74) / 100) && (relY <= (bodyH * 82) / 100);

        if (leftShoulderHi || leftBodyHi || leftLowerDot) {
            const int32_t hiX = outL + 2;
            if (hiX < inR - 2 && hiX >= 0 && hiX < pw) {
                if (leftShoulderHi && isLit && py <= prof.shoulderY + 1) {
                    pt.putPixel(hiX, py, pal.glassWarmRefl);
                } else if (leftBodyHi && (relY == (bodyH * 28) / 100 || relY == (bodyH * 64) / 100)) {
                    pt.putPixel(hiX, py, pal.glassReflection);
                } else {
                    pt.putPixel(hiX, py, pal.glassHighlight);
                }
            }
        }

        // 右侧克制的局部反光（仅肩部与瓶身中上部短段，火焰点燃时肩部带微弱暖冷混合反光）
        const bool rightShoulderRefl = isShoulder && (py >= prof.shoulderY) && (py <= prof.shoulderY + 3);
        const bool rightBodyRefl     = (relY >= (bodyH * 36) / 100) && (relY <= (bodyH * 54) / 100);
        if (rightShoulderRefl || rightBodyRefl) {
            const int32_t rx = outR - 2;
            if (rx > inL + 2 && rx >= 0 && rx < pw) {
                pt.putPixel(rx, py, (rightShoulderRefl && isLit) ? pal.glassWarmRefl : pal.glassReflection);
            }
        }
    }

    (void)invScale;
}

void SpiritBurnerPixelRenderer::drawMetalCollarAndWick(render::PixelCanvas& pt,
                                                      const SpiritBurnerPixelPalette& pal,
                                                      const SpiritBurnerScene& scene,
                                                      float invScale) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   cxP = kBottleCx * invScale;
    const bool    isLit = (scene.firelight_.intensity > 0.12f);

    // 1. 双层硬质金属灯芯座（上层套管 y=[127..133]，下层座环 y=[134..141]）
    const int32_t yTop    = static_cast<int32_t>(lroundf(127.0f * invScale));
    const int32_t yStep   = static_cast<int32_t>(lroundf(134.0f * invScale));
    const int32_t yBot    = static_cast<int32_t>(lroundf(141.0f * invScale));
    const int32_t halfTop = static_cast<int32_t>(lroundf(7.5f * invScale));
    const int32_t halfBot = static_cast<int32_t>(lroundf(12.6f * invScale));

    for (int32_t py = yTop; py <= yBot; ++py) {
        if (py < 0 || py >= ph) continue;
        const bool isUpper = (py < yStep);
        const int32_t hw = isUpper ? halfTop : halfBot;
        const int32_t xL = static_cast<int32_t>(lroundf(cxP)) - hw;
        const int32_t xR = static_cast<int32_t>(lroundf(cxP)) + hw;

        for (int32_t px = xL; px <= xR; ++px) {
            if (px < 0 || px >= pw) continue;
            const float nx = (hw > 0) ? (static_cast<float>(px - static_cast<int32_t>(lroundf(cxP))) / static_cast<float>(hw)) : 0.0f;

            // 硬质金属底缘与右侧阴影轮廓
            if (py == yBot || px == xR || (py == yStep - 1 && isUpper)) {
                pt.putPixel(px, py, pal.metalShadow);
                continue;
            }
            if (px == xL) {
                pt.putPixel(px, py, pal.metalBase);
                continue;
            }

            // 套管顶缘与台阶亮边（燃烧时顶端带局部火光反光）
            if (py == yTop || py == yStep) {
                if (nx > -0.65f && nx < 0.25f) {
                    pt.putPixel(px, py, (py == yTop && isLit) ? pal.glassWarmRefl : pal.metalHighlight);
                } else if (nx < 0.65f) {
                    pt.putPixel(px, py, pal.metalLight);
                } else {
                    pt.putPixel(px, py, pal.metalBase);
                }
                continue;
            }

            // 金属圆柱硬质分阶（左侧一条清晰锐利高光 + 中间冷灰 + 右侧深影）
            if (nx > -0.58f && nx < -0.22f) {
                pt.putPixel(px, py, pal.metalHighlight);
            } else if (nx < 0.28f) {
                pt.putPixel(px, py, pal.metalLight);
            } else if (nx < 0.72f) {
                pt.putPixel(px, py, pal.metalBase);
            } else {
                pt.putPixel(px, py, pal.metalShadow);
            }
        }
    }

    // 套管顶口深色开口槽（表现棉芯从金属座中心穿出）
    const int32_t slotCx = static_cast<int32_t>(lroundf(cxP));
    if (yTop >= 0 && yTop < ph) {
        pt.putPixel(slotCx - 1, yTop, pal.metalShadow);
        pt.putPixel(slotCx,     yTop, pal.metalShadow);
        pt.putPixel(slotCx + 1, yTop, pal.metalShadow);
    }

    // 2. 露出灯芯座上方的编织棉芯（浸润根部 -> 干燥纤维 -> 不可逆顶端焦黑炭化 + 微卷曲）
    const float baseWorldY = 127.2f;
    const float expLen     = clampf(scene.wick_.wickExposure, 7.5f, 11.0f);
    const float tipWorldY  = baseWorldY - expLen;
    const int32_t wStartY  = static_cast<int32_t>(lroundf(tipWorldY * invScale));
    const int32_t wEndY    = static_cast<int32_t>(lroundf(baseWorldY * invScale));
    const float charProg   = clampf(scene.wick_.charProgress, 0.0f, 1.0f);
    const float curl       = clampf(scene.wick_.curlAmount, -1.0f, 1.0f);

    for (int32_t py = wStartY; py <= wEndY; ++py) {
        if (py < 0 || py >= ph) continue;
        const float span = (wEndY > wStartY) ? static_cast<float>(wEndY - wStartY) : 1.0f;
        const float hNorm = clampf(static_cast<float>(wEndY - py) / span, 0.0f, 1.0f); // 0=根部, 1=顶端

        const float curlMask = clampf((hNorm - 0.42f) / 0.58f, 0.0f, 1.0f);
        const float curlOff  = curl * curlMask * curlMask * (0.65f + charProg * 1.15f) * invScale;
        const int32_t wCx    = static_cast<int32_t>(lroundf(cxP + curlOff));

        const float charReach = 0.22f + charProg * 0.42f;
        const bool isCharred  = (hNorm >= 1.0f - charReach) && (charProg > 0.12f || py == wStartY);
        const bool isWetBase  = (hNorm < 0.38f) && (scene.wick_.wetness > 0.25f);
        const bool braidAlt   = ((py & 1) != 0);

        uint16_t leftCol = pal.wickBase;
        uint16_t midCol  = pal.wickBase;
        uint16_t rightCol = pal.wickDark;

        if (isCharred) {
            leftCol  = pal.wickCharred;
            midCol   = (py == wStartY && scene.wickGlow_ > 0.22f) ? pal.wickGlow : pal.wickCharred;
            rightCol = pal.wickCharred;
        } else if (isWetBase) {
            leftCol  = braidAlt ? pal.wickWet : pal.wickDark;
            midCol   = pal.wickWet;
            rightCol = pal.wickDark;
        } else {
            leftCol  = braidAlt ? pal.wickBase : pal.wickDark;
            midCol   = braidAlt ? pal.wickBase : pal.wickWet;
            rightCol = braidAlt ? pal.wickDark : pal.wickBase;
        }

        if (py == wStartY) {
            // 顶端自然略微收尖（1~2px）
            pt.putPixel(wCx, py, midCol);
            if (wCx - 1 >= 0) pt.putPixel(wCx - 1, py, leftCol);
        } else {
            pt.putPixel(wCx - 1, py, leftCol);
            pt.putPixel(wCx,     py, midCol);
            pt.putPixel(wCx + 1, py, rightCol);
        }
    }
}

void SpiritBurnerPixelRenderer::drawSpiritFlame(render::PixelCanvas& pt,
                                                const SpiritBurnerPixelPalette& pal,
                                                const flame::FlameEngine& engine,
                                                const SpiritBurnerScene& scene,
                                                float invScale) {
    if (scene.state_ == SpiritState::CAPPED ||
        scene.state_ == SpiritState::UNCAP_IDLE ||
        scene.state_ == SpiritState::OPENING ||
        scene.flameIntensity_ <= 0.03f) {
        return;
    }

    const flame::FlameField& field = engine.field();
    const uint16_t pw   = pt.width();
    const uint16_t ph   = pt.height();
    const uint16_t srcW = field.width();
    const uint16_t srcH = field.height();
    const uint16_t* data = field.data();
    if (data == nullptr || pw == 0u || ph == 0u || srcW == 0u || srcH == 0u) {
        return;
    }

    // 实验室酒精灯集中蓝焰 4 阶离散映射（阈值收紧，形成干净利落的稳定蓝焰轮廓）
    for (uint16_t py = 0u; py < ph; ++py) {
        const float fy = (static_cast<float>(py) + 0.5f) * static_cast<float>(srcH) / static_cast<float>(ph) - 0.5f;
        const int32_t iy0 = static_cast<int32_t>(clampf(floorf(fy), 0.0f, static_cast<float>(srcH - 1u)));
        const int32_t iy1 = (iy0 + 1 < static_cast<int32_t>(srcH)) ? (iy0 + 1) : iy0;
        const float wy = clampf(fy - static_cast<float>(iy0), 0.0f, 1.0f);

        const uint16_t* row0 = data + static_cast<size_t>(iy0) * srcW;
        const uint16_t* row1 = data + static_cast<size_t>(iy1) * srcW;

        for (uint16_t px = 0u; px < pw; ++px) {
            const float fx = (static_cast<float>(px) + 0.5f) * static_cast<float>(srcW) / static_cast<float>(pw) - 0.5f;
            const int32_t ix0 = static_cast<int32_t>(clampf(floorf(fx), 0.0f, static_cast<float>(srcW - 1u)));
            const int32_t ix1 = (ix0 + 1 < static_cast<int32_t>(srcW)) ? (ix0 + 1) : ix0;
            const float wx = clampf(fx - static_cast<float>(ix0), 0.0f, 1.0f);

            const float t0 = static_cast<float>(row0[ix0]) + (static_cast<float>(row0[ix1]) - static_cast<float>(row0[ix0])) * wx;
            const float t1 = static_cast<float>(row1[ix0]) + (static_cast<float>(row1[ix1]) - static_cast<float>(row1[ix0])) * wx;
            const float temp = t0 + (t1 - t0) * wy;

            if (temp >= 45500.0f) {
                pt.putPixel(px, py, pal.flameHotspot);
            } else if (temp >= 31000.0f) {
                pt.putPixel(px, py, pal.flameCore);
            } else if (temp >= 17500.0f) {
                pt.putPixel(px, py, pal.flameBody);
            } else if (temp >= 7200.0f) {
                pt.putPixel(px, py, pal.flameOuter);
            }
        }
    }

    // 火焰根部与棉芯顶端自然贴合（标志性钴蓝根部护翼）
    if (scene.flameIntensity_ > 0.25f) {
        const int32_t rCx = static_cast<int32_t>(lroundf((kBottleCx + scene.wick_.curlAmount * 0.65f) * invScale));
        const int32_t rCy = static_cast<int32_t>(lroundf(118.0f * invScale));
        pt.putPixel(rCx - 2, rCy,     pal.flameOuter);
        pt.putPixel(rCx + 2, rCy,     pal.flameOuter);
        pt.putPixel(rCx - 1, rCy + 1, pal.flameOuter);
        pt.putPixel(rCx + 1, rCy + 1, pal.flameOuter);
    }
}

void SpiritBurnerPixelRenderer::drawAfterSmoke(render::PixelCanvas& pt,
                                               const SpiritBurnerPixelPalette& pal,
                                               const SpiritBurnerScene& scene,
                                               float invScale) {
    for (size_t i = 0; i < wood::SmokeWispSystem::kMaxWisps; ++i) {
        float x = 0.0f, y = 0.0f, w = 0.0f, aNorm = 0.0f;
        uint8_t seed = 0u;
        if (!scene.afterSmoke_.getWispState(i, x, y, w, aNorm, seed)) {
            continue;
        }
        const int32_t sx = static_cast<int32_t>(lroundf(x * invScale));
        const int32_t sy = static_cast<int32_t>(lroundf(y * invScale));
        pt.putPixel(sx, sy, (aNorm > 0.45f) ? pal.smokeMid : pal.smokeDim);
        if (w > 3.6f && aNorm > 0.25f) {
            const int32_t ox = ((seed & 1u) != 0u) ? 1 : -1;
            pt.putPixel(sx + ox, sy, pal.smokeDim);
        }
    }
}

void SpiritBurnerPixelRenderer::drawGlassCap(render::PixelCanvas& pt,
                                             const SpiritBurnerPixelPalette& pal,
                                             const SpiritBurnerScene& scene,
                                             float invScale) {
    if (scene.capProgress_ >= 0.99f) {
        return;
    }

    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const float   scaleF = 1.0f / invScale;

    // 复用与 Normal Renderer 完全一致的灯帽抬起 + 右上方弧线外翻旋转轨迹
    const float p         = clampf(scene.capProgress_, 0.0f, 1.0f);
    const float liftP     = clampf(p / 0.22f, 0.0f, 1.0f);
    const float swingP    = clampf((p - 0.10f) / 0.90f, 0.0f, 1.0f);
    const float swingEase = swingP * swingP * (3.0f - 2.0f * swingP);

    const float cx        = kBottleCx + swingEase * 68.0f;
    const float botY      = 136.0f - liftP * 10.0f - sinf(swingEase * 1.25f) * 58.0f;
    const float angle     = swingEase * 0.74f;
    const float cosA      = cosf(angle);
    const float sinA      = sinf(angle);

    const float capH      = 26.0f;
    const float pivotY    = botY - capH * 0.45f;
    const float baseHalfW = 14.2f;
    const float localTopY = -capH * 0.55f;
    const float localBotY =  capH * 0.45f;

    const int32_t yStart = static_cast<int32_t>(floorf((pivotY - 26.0f) * invScale));
    const int32_t yEnd   = static_cast<int32_t>(ceilf ((pivotY + 22.0f) * invScale));
    const int32_t xStart = static_cast<int32_t>(floorf((cx - 26.0f) * invScale));
    const int32_t xEnd   = static_cast<int32_t>(ceilf ((cx + 26.0f) * invScale));

    for (int32_t py = yStart; py <= yEnd; ++py) {
        if (py < 0 || py >= ph) continue;
        const float wy = (static_cast<float>(py) + 0.5f) * scaleF - pivotY;

        for (int32_t px = xStart; px <= xEnd; ++px) {
            if (px < 0 || px >= pw) continue;
            const float wx = (static_cast<float>(px) + 0.5f) * scaleF - cx;

            const float lx =  wx * cosA + wy * sinA;
            const float ly = -wx * sinA + wy * cosA;

            float hw = 0.0f;
            bool isKnob = false;
            if (ly >= localTopY && ly <= localBotY) {
                const float u = (ly - localTopY) / capH;
                hw = (u < 0.32f)
                         ? (baseHalfW * sqrtf(clampf(u / 0.32f, 0.0f, 1.0f)) * 0.88f)
                         : (baseHalfW * (0.88f + 0.12f * ((u - 0.32f) / 0.68f)));
            } else if (ly >= localTopY - 5.2f && ly < localTopY) {
                const float ku = (ly - (localTopY - 2.6f)) / 2.8f;
                hw = 3.8f * sqrtf(clampf(1.0f - ku * ku, 0.0f, 1.0f));
                isKnob = true;
            }

            if (hw <= 0.8f) continue;
            const float absDx = fabsf(lx);
            if (absDx > hw) continue;

            // 透明像素玻璃帽：仅绘制清晰外轮廓、底部扣合唇缘、顶部圆钮与左侧弧形高光，中央保持透明透出棉芯
            const bool isOuterRim = (hw - absDx <= scaleF * 1.15f);
            const bool isTopRim   = (!isKnob && ly <= localTopY + scaleF * 1.1f);
            const bool isBotLip   = (ly >= localBotY - scaleF * 1.2f);
            const float nx        = clampf(lx / hw, -1.0f, 1.0f);
            const bool isLeftHi   = (!isKnob && nx > -0.74f && nx < -0.42f &&
                                     ly > localTopY + 4.0f && ly < localBotY - 5.0f);

            if (isKnob) {
                pt.putPixel(px, py, (lx < 0.0f) ? pal.glassHighlight : pal.glassEdge);
            } else if (isBotLip) {
                pt.putPixel(px, py, (lx < 0.0f) ? pal.glassEdge : pal.glassEdgeDark);
            } else if (isOuterRim || isTopRim) {
                pt.putPixel(px, py, (lx <= 0.0f) ? pal.glassEdge : pal.glassEdgeDark);
            } else if (isLeftHi) {
                pt.putPixel(px, py, pal.glassHighlight);
            }
        }
    }
}

void SpiritBurnerPixelRenderer::render(render::PixelCanvas& pt,
                                       uint16_t* dstBuf,
                                       uint16_t dstW,
                                       uint16_t dstH,
                                       uint8_t scale,
                                       bool byteSwap,
                                       const flame::FlameEngine& engine,
                                       const SpiritBurnerScene& scene) {
#if PIXEL_RENDER_SCALE == 3
    const uint16_t logW = 45u;
    const uint16_t logH = 80u;
    (void)scale;
    const uint8_t effScale = 3u;
#else
    const uint16_t logW = 68u;
    const uint16_t logH = 120u;
    (void)scale;
    const uint8_t effScale = 2u;
#endif

    if (!pt.configure(logW, logH, effScale)) {
        return;
    }

    ensureProfileCache(logW, logH, effScale, scene);
    const BottleProfileCache& prof = profileCache();
    const SpiritBurnerPixelPalette pal = SpiritBurnerPixelPalette::make(byteSwap);
    const float invScale = 1.0f / static_cast<float>(effScale);

    // 严格按物理前后遮挡层次绘制：
    // 1. 冷暗实验室背景与克制蓝焰微晕
    drawBackgroundGlow(pt, pal, scene, invScale, effScale);

    // 2. 瓶内编织棉绳（位于液体与玻璃内部）
    drawBottleWickRope(pt, pal, scene, invScale);

    // 3. 透明酒精液体与弯月面（自然跟随液位与 IMU 倾斜）
    drawAlcoholLiquid(pt, pal, scene, prof, invScale);

    // 4. 透明玻璃容器轮廓、厚底折射与非连续高光
    drawGlassVessel(pt, pal, scene, prof, invScale);

    // 5. 硬质金属灯芯座与露出棉芯（浸润/干燥/炭化/卷曲）
    drawMetalCollarAndWick(pt, pal, scene, invScale);

    // 6. 集中清澈的实验室蓝焰（直接消费 FlameEngine 唯一模拟场）
    drawSpiritFlame(pt, pal, engine, scene, invScale);

    // 7. 熄灭后轻烟与旋转透明像素玻璃灯帽
    drawAfterSmoke(pt, pal, scene, invScale);
    drawGlassCap(pt, pal, scene, invScale);

    // 8. 严格整数倍最近邻输出
    pt.presentNearest(dstBuf, dstW, dstH);
}

} // namespace scene
