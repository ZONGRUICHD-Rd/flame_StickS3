#include "FireplacePixelRenderer.h"
#include "SparkSystem.h"
#include "../flame/FlameEngine.h"
#include "../render/PixelColorMapper.h"
#include "../wood/WoodLifecycleSystem.h"
#include "../wood/WoodLifecycleConfig.h"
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

} // namespace

FireplacePixelPalette FireplacePixelPalette::make(bool byteSwap) {
    FireplacePixelPalette p{};
    p.hearthDark  = render::PixelPalette::pack(10,   8,  10, byteSwap);
    p.stoneShadow = render::PixelPalette::pack(34,  24,  24, byteSwap);
    p.stoneBase   = render::PixelPalette::pack(66,  44,  38, byteSwap);
    p.stoneLight  = render::PixelPalette::pack(114, 68,  48, byteSwap);

    p.woodDark    = render::PixelPalette::pack(28,  18,  14, byteSwap); // 焦黑木炭与深树皮
    p.woodToast   = render::PixelPalette::pack(96,  52,  28, byteSwap); // 预热烘烤褐
    p.woodBase    = render::PixelPalette::pack(148, 92,  48, byteSwap); // 原木主体
    p.woodLight   = render::PixelPalette::pack(204, 146, 86, byteSwap); // 木材受光亮面/木纹
    p.woodCutCore = render::PixelPalette::pack(226, 188, 128, byteSwap);// 横截面亮木芯

    p.emberDark   = render::PixelPalette::pack(142, 32,  12, byteSwap);
    p.emberHot    = render::PixelPalette::pack(242, 88,  16, byteSwap);
    p.ashDark     = render::PixelPalette::pack(54,  48,  48, byteSwap);
    p.ashLight    = render::PixelPalette::pack(92,  84,  80, byteSwap);

    p.smokeDim    = render::PixelPalette::pack(38,  34,  36, byteSwap);
    p.smokeMid    = render::PixelPalette::pack(68,  60,  58, byteSwap);

    p.sparkBright = render::PixelPalette::pack(255, 232, 88, byteSwap);
    p.sparkFade   = render::PixelPalette::pack(232, 86,  14, byteSwap);

    p.flame5      = render::PixelPalette::makeWarmFlame5(byteSwap);
    return p;
}

void FireplacePixelRenderer::drawHearthAndBricks(render::PixelCanvas& pt,
                                                 const FireplacePixelPalette& pal,
                                                 float surfaceLight,
                                                 float emberLight,
                                                 float buoyX) {
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    pt.clear(pal.hearthDark);

    // 1. 炉膛错落砌筑耐火砖石（受火焰与余烬照亮产生清晰的 3 阶像素色块，绝无平滑渐变）
    const int32_t brickW = (pw >= 100) ? 12 : 8;
    const int32_t brickH = (ph >= 60)  ? 6  : 4;
    const int32_t wallStartY = (ph * 18) / 68;
    const int32_t floorY     = (ph * 58) / 68;

    const float fireCx = static_cast<float>(pw) * 0.5f + buoyX * (static_cast<float>(pw) * 0.08f);
    const float fireCy = static_cast<float>(ph) * 0.62f;
    const float litAmt = clampf(surfaceLight * 0.85f + emberLight * 0.35f, 0.12f, 1.10f);

    for (int32_t by = wallStartY, rowIdx = 0; by < floorY; by += brickH, ++rowIdx) {
        const int32_t xOff = ((rowIdx & 1) != 0) ? (brickW / 2) : 0;
        for (int32_t bx = -xOff; bx < pw; bx += brickW) {
            const int32_t innerW = brickW - 1;
            const int32_t innerH = brickH - 1;
            const float cx = static_cast<float>(bx + innerW / 2);
            const float cy = static_cast<float>(by + innerH / 2);
            const float dx = (cx - fireCx) / (static_cast<float>(pw) * 0.46f);
            const float dy = (cy - fireCy) / (static_cast<float>(ph) * 0.45f);
            const float d  = sqrtf(dx * dx + dy * dy);

            const float brickIllum = (1.0f - clampf(d, 0.0f, 1.0f)) * litAmt;
            // 仅照亮炉膛内侧砖石，外缘自然沉入深暗炉膛
            if (brickIllum < 0.14f) {
                continue;
            }

            uint16_t bCol = pal.stoneShadow;
            if (brickIllum > 0.52f) {
                bCol = pal.stoneLight;
            } else if (brickIllum > 0.28f) {
                bCol = pal.stoneBase;
            }

            pt.fillRect(bx + 1, by + 1, innerW, innerH, bCol);
            // 面向火心的砖块边缘加 1px 亮边反光，强化像素立体砖缝感
            if (brickIllum > 0.40f) {
                pt.drawHLine(bx + 1, by + innerH, innerW, (brickIllum > 0.62f) ? pal.stoneLight : pal.stoneBase);
            }
        }
    }

    // 2. 炉膛底部暗床（随余烬亮度柔和照亮中央，边缘自然融入深暗炉膛，避免出现整条灰/黑矩形底栏）
    if (emberLight > 0.22f) {
        const int32_t litHalfW = static_cast<int32_t>(static_cast<float>(pw) * (0.28f + 0.14f * clampf(emberLight, 0.0f, 1.0f)));
        const int32_t fx0 = (pw / 2) - litHalfW;
        const int32_t fw  = litHalfW * 2;
        pt.fillRect(fx0, floorY + 1, fw, ph - floorY - 1, pal.stoneShadow);
    }
}

void FireplacePixelRenderer::drawWoodLayer(render::PixelCanvas& pt,
                                           const FireplacePixelPalette& pal,
                                           const wood::WoodLifecycleSystem& woodSys,
                                           float invScale,
                                           bool backLayer) {
    const wood::WoodLog* logs = woodSys.logs();
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());

    for (size_t i = 0; i < wood::WoodLifecycleSystem::maxLogs(); ++i) {
        const wood::WoodLog& log = logs[i];
        if (!log.active || log.isBackLayer != backLayer) {
            continue;
        }
        // 已完全断裂且所有分段都彻底化为冷炭的跳过
        if (log.segs[0].state == wood::SegmentState::FRACTURED &&
            log.segs[1].state == wood::SegmentState::FRACTURED &&
            log.segs[2].state == wood::SegmentState::FRACTURED) {
            continue;
        }

        const float x0 = roundf(log.x0 * invScale);
        const float y0 = roundf(log.y0 * invScale);
        const float x1 = roundf(log.x1 * invScale);
        const float y1 = roundf(log.y1 * invScale);
        const float r0 = clampf(log.r0 * invScale, 1.3f, 6.5f);
        const float r1 = clampf(log.r1 * invScale, 1.3f, 6.5f);

        const float dx = x1 - x0;
        const float dy = y1 - y0;
        const float len = sqrtf(dx * dx + dy * dy);
        if (len < 1.5f) continue;

        const float invLen = 1.0f / len;
        const float tx = dx * invLen;
        const float ty = dy * invLen;
        // 统一法向指向上方/外侧
        float nx = -ty;
        float ny =  tx;
        if (ny > 0.0f) {
            nx = -nx;
            ny = -ny;
        }

        const float maxR = (r0 > r1 ? r0 : r1) + 2.0f;
        const int32_t minX = static_cast<int32_t>(floorf(((x0 < x1) ? x0 : x1) - maxR));
        const int32_t maxX = static_cast<int32_t>(ceilf (((x0 > x1) ? x0 : x1) + maxR));
        const int32_t minY = static_cast<int32_t>(floorf(((y0 < y1) ? y0 : y1) - maxR));
        const int32_t maxY = static_cast<int32_t>(ceilf (((y0 > y1) ? y0 : y1) + maxR));

        for (int32_t py = minY; py <= maxY; ++py) {
            if (py < 0 || py >= ph) continue;
            const float relY = static_cast<float>(py) - y0;

            for (int32_t px = minX; px <= maxX; ++px) {
                if (px < 0 || px >= pw) continue;
                const float relX = static_cast<float>(px) - x0;

                const float sAlong = relX * tx + relY * ty;
                if (sAlong < -0.6f || sAlong > len + 0.6f) continue;

                const float u = clampf(sAlong * invLen, 0.0f, 1.0f);
                // 若对应分段已断裂脱离则不绘制
                const size_t segIdx = (u < 0.333f) ? 0u : ((u < 0.666f) ? 1u : 2u);
                if (log.segs[segIdx].state == wood::SegmentState::FRACTURED) {
                    continue;
                }

                // 连续插值查询 16 区段局部炭化与余烬强度（消除区段边界硬切形成的笔直黑块）
                const float zPos = u * static_cast<float>(wood::LOG_CHAR_ZONES - 1u);
                const size_t z0 = static_cast<size_t>(clampf(floorf(zPos), 0.0f, static_cast<float>(wood::LOG_CHAR_ZONES - 1u)));
                const size_t z1 = (z0 + 1u < wood::LOG_CHAR_ZONES) ? (z0 + 1u) : z0;
                const float  zf = clampf(zPos - static_cast<float>(z0), 0.0f, 1.0f);
                const float zPre   = lerpf(log.zonePreheat[z0], log.zonePreheat[z1], zf);
                const float zChar  = lerpf(log.zoneChar[z0],    log.zoneChar[z1],    zf);
                const float zEmber = lerpf(log.zoneEmber[z0],   log.zoneEmber[z1],   zf);

                // 炭化区自然蚀薄 + 轻微有机像素凹凸，避免黑炭变成笔直实心黑条
                const float charNotch = (zChar > 0.45f && (((px * 5 + static_cast<int32_t>(log.rngSeed)) & 3) == 0)) ? 0.55f : 0.0f;
                const float halfH = clampf(lerpf(r0, r1, u) * (1.0f - zChar * 0.34f) - charNotch, 0.85f, 6.5f);
                const float fw = relX * nx + relY * ny; // 正=上表面受火光面, 负=底面暗部
                if (fabsf(fw) > halfH) continue;

                const float wNorm = fw / (halfH > 0.2f ? halfH : 1.0f);
                const bool isTopBorder = (fw > halfH - 0.95f);
                const bool isBotBorder = (fw < -halfH + 0.95f);
                const uint32_t hash = static_cast<uint32_t>(px * 73 + py * 151) ^ log.rngSeed;

                uint16_t col = pal.woodBase;
                if (isBotBorder || isTopBorder) {
                    // 燃烧炭化边缘透出暗红/橙红余烬火边，不再用死黑框硬截断火焰
                    if (zEmber > 0.28f && (isBotBorder || zChar > 0.45f)) {
                        col = (zEmber > 0.62f) ? pal.emberHot : pal.emberDark;
                    } else if (zChar > 0.50f && log.ashCoverage > 0.45f && ((hash & 3u) == 0u)) {
                        col = pal.ashDark;
                    } else {
                        col = pal.woodDark;
                    }
                } else if (zChar > 0.60f) {
                    // 深度炭化区：暗炭基底 + 活跃橙红余烬裂纹脉络（不再出现大块死黑条）
                    if (zEmber > 0.20f && ((hash & 3u) == 0u)) {
                        col = (zEmber > 0.58f && ((hash & 4u) != 0u)) ? pal.emberHot : pal.emberDark;
                    } else if (log.ashCoverage > 0.40f && ((hash & 7u) == 1u)) {
                        col = pal.ashDark;
                    } else {
                        col = pal.woodDark;
                    }
                } else if (zChar > 0.28f) {
                    // 过渡焦化区：烘烤深褐与不规则焦黑斑纹自然交错，柔和衔接原木与炭化区
                    const bool charPatch = ((hash & 3u) == 0u) || (zChar > 0.46f && ((hash & 1u) == 0u));
                    if (zEmber > 0.35f && ((hash & 7u) == 2u)) {
                        col = pal.emberDark;
                    } else {
                        col = charPatch ? pal.woodDark : pal.woodToast;
                    }
                } else if (zPre > 0.35f) {
                    col = (wNorm > 0.25f) ? pal.woodBase : pal.woodToast;
                } else {
                    // 新鲜木柴：上缘受火光照亮、中段树皮纹理、下缘阴影
                    if (backLayer) {
                        col = (wNorm > 0.30f) ? pal.woodToast : pal.woodDark;
                    } else if (wNorm > 0.35f) {
                        col = pal.woodLight;
                    } else if (wNorm < -0.35f) {
                        col = pal.woodDark;
                    } else {
                        const bool barkGrain = (((static_cast<int32_t>(sAlong) + static_cast<int32_t>(log.rngSeed)) % 6) == 0);
                        col = barkGrain ? pal.woodToast : pal.woodBase;
                    }
                }

                // 横截面端面（两端暴露出的亮木芯）
                if ((sAlong < 1.2f || sAlong > len - 1.2f) && !isTopBorder && !isBotBorder && zChar < 0.45f) {
                    col = backLayer ? pal.woodBase : pal.woodCutCore;
                }

                pt.putPixel(px, py, col);
            }
        }
    }
}

void FireplacePixelRenderer::drawEmberBed(render::PixelCanvas& pt,
                                          const FireplacePixelPalette& pal,
                                          const wood::WoodLifecycleSystem& woodSys,
                                          float invScale) {
    const wood::EmberBed& bed = woodSys.emberBed();
    const int32_t pw = static_cast<int32_t>(pt.width());
    const int32_t ph = static_cast<int32_t>(pt.height());
    const int32_t floorY = ph - 1;

    // 1. 24 列灰烬与底层余烬轮廓
    for (size_t i = 0; i < wood::EmberBed::colCount(); ++i) {
        float ashH = 0.0f, glow = 0.0f;
        int8_t bias = 0;
        if (!bed.getColumnState(i, ashH, glow, bias)) continue;

        const float worldX0 = static_cast<float>(wood::EmberBed::kBedLeftX + static_cast<int16_t>(i) * wood::EmberBed::kBedColW);
        const float worldX1 = worldX0 + static_cast<float>(wood::EmberBed::kBedColW);
        const int32_t px0 = static_cast<int32_t>(lroundf(worldX0 * invScale));
        const int32_t px1 = static_cast<int32_t>(lroundf(worldX1 * invScale));
        const int32_t hPx = static_cast<int32_t>(clampf((ashH + static_cast<float>(bias)) * invScale, 1.0f, 8.0f));
        const int32_t topY = floorY - hPx;

        for (int32_t px = px0; px < px1; ++px) {
            if (px < 0 || px >= pw) continue;
            for (int32_t py = topY; py <= floorY; ++py) {
                if (py < 0 || py >= ph) continue;
                uint16_t c = pal.ashDark;
                if (py == topY && ashH > 2.5f) {
                    c = (((px + static_cast<int32_t>(i)) & 1) == 0) ? pal.ashLight : pal.ashDark;
                } else if (glow > 0.28f && (((px + py) & 3) == 0)) {
                    c = (glow > 0.62f) ? pal.emberHot : pal.emberDark;
                }
                pt.putPixel(px, py, c);
            }
        }
    }

    // 2. 18 块独立不规则炭块（暗炭轮廓 + 内部红橙热区 + 裂纹 + 少量亮热斑）
    for (size_t i = 0; i < wood::EmberBed::kMaxEmberChunks; ++i) {
        float wx = 0.0f, wy = 0.0f, ww = 0.0f, wh = 0.0f, ember = 0.0f, ash = 0.0f;
        uint8_t seed = 0u;
        bool buried = false;
        if (!bed.getChunkState(i, wx, wy, ww, wh, ember, ash, seed, buried)) continue;

        const int32_t cx = static_cast<int32_t>(lroundf(wx * invScale));
        const int32_t cy = static_cast<int32_t>(lroundf(wy * invScale));
        const int32_t rx = static_cast<int32_t>(clampf(ww * 0.5f * invScale, 1.0f, 4.0f));
        const int32_t ry = static_cast<int32_t>(clampf(wh * 0.5f * invScale, 1.0f, 3.0f));

        // 暗炭基底
        pt.fillRect(cx - rx, cy - ry, rx * 2 + 1, ry * 2, pal.woodDark);
        if (ash > 0.45f) {
            pt.putPixel(cx - rx, cy - ry, pal.ashDark);
        }
        // 内部红/橙余烬热点与不规则裂纹
        if (ember > 0.16f) {
            const uint16_t eCol = (ember > 0.58f) ? pal.emberHot : pal.emberDark;
            pt.putPixel(cx, cy, eCol);
            if (rx >= 2 && (seed & 1u) != 0u) {
                pt.putPixel(cx + ((seed & 2u) ? 1 : -1), cy, pal.emberDark);
            }
        }
    }
}

void FireplacePixelRenderer::drawSmoke(render::PixelCanvas& pt,
                                       const FireplacePixelPalette& pal,
                                       const wood::WoodLifecycleSystem& woodSys,
                                       float invScale) {
    const wood::SmokeWispSystem& smoke = woodSys.smokeSystem();
    for (size_t i = 0; i < wood::SmokeWispSystem::kMaxWisps; ++i) {
        float wx = 0.0f, wy = 0.0f, ww = 0.0f, alpha = 0.0f;
        uint8_t seed = 0u;
        if (!smoke.getWispState(i, wx, wy, ww, alpha, seed)) continue;

        const int32_t sx = static_cast<int32_t>(lroundf(wx * invScale));
        const int32_t sy = static_cast<int32_t>(lroundf(wy * invScale));
        const uint16_t sCol = (alpha > 0.45f) ? pal.smokeMid : pal.smokeDim;
        pt.putPixel(sx, sy, sCol);
        if (ww > 4.0f && alpha > 0.25f) {
            const int32_t ox = ((seed & 1u) != 0u) ? 1 : -1;
            pt.putPixel(sx + ox, sy, pal.smokeDim);
            pt.putPixel(sx, sy - 1, pal.smokeDim);
        }
    }
}

void FireplacePixelRenderer::drawSparks(render::PixelCanvas& pt,
                                        const FireplacePixelPalette& pal,
                                        const SparkSystem& sparks,
                                        float invScale) {
    for (size_t i = 0; i < SparkSystem::MAX_SPARKS; ++i) {
        float wx = 0.0f, wy = 0.0f, fade = 0.0f;
        uint8_t sz = 1u;
        if (!sparks.getSparkState(i, wx, wy, fade, sz)) continue;

        const int32_t sx = static_cast<int32_t>(lroundf(wx * invScale));
        const int32_t sy = static_cast<int32_t>(lroundf(wy * invScale));
        const uint16_t col = (fade > 0.55f) ? pal.sparkBright : ((fade > 0.22f) ? pal.sparkFade : pal.emberDark);
        pt.putPixel(sx, sy, col);
        if (sz >= 2u && fade > 0.60f) {
            pt.putPixel(sx + 1, sy, pal.sparkFade);
        }
    }
}

void FireplacePixelRenderer::render(render::PixelCanvas& pt,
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
                                    float buoyY) {
    (void)buoyY;
    const uint16_t logW = (scale == 3u) ? 80u : 120u;
    const uint16_t logH = (scale == 3u) ? 45u : 68u;
    if (!pt.configure(logW, logH, scale)) {
        return;
    }

    const float invScale = 1.0f / static_cast<float>(scale);
    const FireplacePixelPalette pal = FireplacePixelPalette::make(byteSwap);

    // 1. 炉膛与耐火砖石分层受光背景
    drawHearthAndBricks(pt, pal, surfaceLight, emberLight, buoyX);

    // 2. 后层木柴 + 烟气（置于火焰主体之前）
    drawWoodLayer(pt, pal, woodSys, invScale, /*backLayer=*/true);
    drawSmoke(pt, pal, woodSys, invScale);

    // 3. 5 阶锐利像素火焰（直接消费 FlameEngine 唯一模拟温度场）
    render::PixelColorMapper::renderFlameField5(pt, engine.field(), pal.flame5);

    // 4. 余烬床与独立炭块
    drawEmberBed(pt, pal, woodSys, invScale);

    // 5. 前层交错木柴（遮挡后层火焰根部，保留树皮、断面、焦黑裂纹）
    drawWoodLayer(pt, pal, woodSys, invScale, /*backLayer=*/false);

    // 6. 最前景像素火星
    if (sparks != nullptr) {
        drawSparks(pt, pal, *sparks, invScale);
    }

    // 7. 严格整数倍最近邻输出
    pt.presentNearest(dstBuf, dstW, dstH);
}

} // namespace scene
