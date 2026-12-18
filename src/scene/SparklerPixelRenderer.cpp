#include "SparklerPixelRenderer.h"
#include "SparklerScene.h"
#include <M5GFX.h>
#include <math.h>

namespace scene {

SparklerPixelPalette SparklerPixelPalette::make(bool byteSwap) {
    SparklerPixelPalette p{};
    auto c = [byteSwap](uint8_t r, uint8_t g, uint8_t b) {
        const uint16_t raw = lgfx::color565(r, g, b);
        return byteSwap ? static_cast<uint16_t>((raw << 8) | (raw >> 8)) : raw;
    };

    p.bgDeep         = c(0, 0, 0);
    p.sparkWhite     = c(255, 252, 212);
    p.sparkYellow    = c(255, 232, 104);
    p.sparkGold      = c(255, 190, 44);
    p.sparkOrange    = c(232, 118, 18);
    p.sparkDimOrange = c(160, 56, 8);
    p.emberRed       = c(155, 36, 10);

    p.coatDark       = c(58, 60, 66);
    p.coatMid        = c(92, 96, 104);
    p.coatLight      = c(116, 120, 126);

    p.burntDark      = c(20, 17, 15);
    p.burntMid       = c(36, 30, 26);

    p.wireBody       = c(76, 82, 90);
    p.wireSpec       = c(128, 134, 142);
    return p;
}

void SparklerPixelRenderer::drawRod(render::PixelCanvas& pt,
                                    const SparklerPixelPalette& pal,
                                    SparklerState state,
                                    int32_t lx,
                                    int32_t ly,
                                    int32_t coatedStartY,
                                    int32_t coatedEndY,
                                    int32_t logicalH) {
    // 1. 已燃烧区域（coatedStartY .. ly - 1）：黑灰/深棕碳化像素 + 刚燃烧过的余热发红渐变
    const int32_t burntEnd = (ly - 1 < coatedEndY) ? (ly - 1) : coatedEndY;
    if (state != SparklerState::UNLIT && burntEnd >= coatedStartY) {
        for (int32_t y = coatedStartY; y <= burntEnd; ++y) {
            const uint32_t h   = static_cast<uint32_t>(y) * 2654435761u;
            const int32_t dist = burntEnd - y;
            uint16_t centerCol = pal.burntMid;
            uint16_t sideCol   = ((h & 0x03u) == 0u) ? pal.burntMid : pal.burntDark;
            if (state != SparklerState::EXTINGUISHED) {
                if (dist < 4 && state != SparklerState::EMBER) {
                    centerCol = pal.sparkOrange;
                    sideCol   = pal.emberRed;
                } else if (dist < 11) {
                    centerCol = pal.emberRed;
                }
            }
            pt.putPixel(lx - 1, y, sideCol);
            pt.putPixel(lx,     y, centerCol);
            pt.putPixel(lx + 1, y, sideCol);
        }
    }

    // 2. 未燃烧涂层区域（unburntStart .. coatedEndY）：3px 宽颗粒状暗银灰涂层
    const int32_t unburntStart = (state == SparklerState::UNLIT) ? coatedStartY : (ly + 2);
    if (unburntStart <= coatedEndY) {
        for (int32_t y = unburntStart; y <= coatedEndY; ++y) {
            const uint32_t h = static_cast<uint32_t>(y) * 2246822519u;
            pt.putPixel(lx - 1, y, pal.coatDark);
            pt.putPixel(lx,     y, ((h & 0x03u) == 0u) ? pal.coatLight : pal.coatMid);
            pt.putPixel(lx + 1, y, ((h & 0x04u) == 0u) ? pal.coatMid : pal.coatDark);
        }
    }

    // 3. 正在燃烧前沿（紧邻 ly 下方橙红高亮）
    if (state != SparklerState::UNLIT && state != SparklerState::EXTINGUISHED) {
        if (ly + 2 <= coatedEndY) {
            pt.putPixel(lx, ly + 2, (state == SparklerState::EMBER) ? pal.emberRed : pal.sparkOrange);
        }
        if (ly + 3 <= coatedEndY && state != SparklerState::EMBER) {
            pt.putPixel(lx, ly + 3, pal.sparkDimOrange);
        }
    }

    // 4. 裸露金属手柄（coatedEndY + 1 .. logicalH - 1）：1px 连续细金属线 + 少量反光
    for (int32_t y = coatedEndY + 1; y < logicalH; ++y) {
        pt.putPixel(lx, y, ((y % 7) == 0) ? pal.wireSpec : pal.wireBody);
    }
}

void SparklerPixelRenderer::drawCore(render::PixelCanvas& pt,
                                     const SparklerPixelPalette& pal,
                                     SparklerState state,
                                     float stateElapsed,
                                     float ignitingDur,
                                     float fadingDur,
                                     float emberDur,
                                     float corePhase,
                                     float flashIntensity,
                                     int32_t lx,
                                     int32_t ly) {
    if (state == SparklerState::UNLIT || state == SparklerState::EXTINGUISHED) {
        return;
    }

    if (state == SparklerState::EMBER) {
        const float t = stateElapsed / emberDur;
        if (t < 0.85f && sinf(corePhase * 0.6f) > -0.3f) {
            pt.putPixel(lx, ly, pal.emberRed);
        }
        return;
    }

    float scale = 1.0f;
    if (state == SparklerState::IGNITING) {
        scale = 0.35f + 0.65f * (stateElapsed / ignitingDur);
    } else if (state == SparklerState::FADING) {
        scale = 1.0f - 0.55f * (stateElapsed / fadingDur);
    }

    // 外围不规则橙黄/金黄像素
    if (scale > 0.55f) {
        const int32_t ox = (sinf(corePhase * 1.7f) >= 0.0f) ? 3 : -3;
        const int32_t oy = (cosf(corePhase * 1.3f) >= 0.0f) ? 2 : -2;
        pt.putPixel(lx + ox, ly + oy, pal.sparkOrange);
        pt.putPixel(lx - ox, ly - oy, pal.sparkDimOrange);
        pt.putPixel(lx - 2, ly, pal.sparkGold);
        pt.putPixel(lx + 2, ly, pal.sparkGold);
        pt.putPixel(lx, ly - 2, pal.sparkGold);
        pt.putPixel(lx, ly + 2, pal.sparkGold);
    }

    // 活跃燃烧层（亮黄/金黄过曝团）
    pt.fillRect(lx - 1, ly - 1, 3, 3, pal.sparkYellow);

    // 高温过曝中心（黄白高亮点团）
    pt.putPixel(lx, ly, pal.sparkWhite);
    if (scale > 0.65f) {
        pt.putPixel(lx - 1, ly, pal.sparkWhite);
        pt.putPixel(lx + 1, ly, pal.sparkWhite);
        pt.putPixel(lx, ly - 1, pal.sparkWhite);
        pt.putPixel(lx, ly + 1, pal.sparkWhite);
    }
}

void SparklerPixelRenderer::drawSparks(render::PixelCanvas& pt,
                                       const SparklerPixelPalette& pal,
                                       const SparklerParticleModel& particles,
                                       float invScale) {
    const auto* list = particles.particles();
    for (size_t i = 0; i < SparklerParticleModel::MAX_PARTICLES; ++i) {
        const auto& p = list[i];
        if (!p.active || p.brightness <= 0.04f) {
            continue;
        }

        const int32_t px = static_cast<int32_t>(roundf(p.x * invScale));
        const int32_t py = static_cast<int32_t>(roundf(p.y * invScale));

        uint16_t headCol = pal.sparkGold;
        if (p.type == SparklerParticleType::BRIGHT && p.brightness > 0.72f) {
            headCol = pal.sparkWhite;
        } else if (p.brightness > 0.65f) {
            headCol = pal.sparkYellow;
        } else if (p.brightness > 0.35f) {
            headCol = pal.sparkGold;
        } else if (p.brightness > 0.16f) {
            headCol = pal.sparkOrange;
        } else {
            headCol = pal.sparkDimOrange;
        }

        if (p.shape == SparkShape::STARBURST) {
            // 离散斜十字 / 正十字星芒
            const bool diag = (p.starSeed & 1u) != 0u;
            const uint16_t tipCol = (p.brightness > 0.5f) ? pal.sparkGold : pal.sparkOrange;
            if (diag) {
                pt.putPixel(px - 1, py - 1, tipCol);
                pt.putPixel(px + 1, py - 1, tipCol);
                pt.putPixel(px - 1, py + 1, tipCol);
                pt.putPixel(px + 1, py + 1, tipCol);
            } else {
                pt.putPixel(px - 1, py, tipCol);
                pt.putPixel(px + 1, py, tipCol);
                pt.putPixel(px, py - 1, tipCol);
                pt.putPixel(px, py + 1, tipCol);
            }
            pt.putPixel(px, py, headCol);
        } else {
            // STREAK：沿历史位置绘制离散像素链
            if (p.shape == SparkShape::STREAK && p.hasTrail && p.trailCount >= 2u) {
                const uint8_t maxPts = (p.trailCount - 1u < 5u) ? (p.trailCount - 1u) : 5u;
                for (uint8_t s = 0; s < maxPts; ++s) {
                    const uint8_t idx = static_cast<uint8_t>(
                        (p.trailHead + SparklerParticleModel::TRAIL_LEN - 1u - s) % SparklerParticleModel::TRAIL_LEN);
                    const int32_t tx = static_cast<int32_t>(roundf(p.trailX[idx] * invScale));
                    const int32_t ty = static_cast<int32_t>(roundf(p.trailY[idx] * invScale));
                    const uint16_t tCol = (s <= 1u) ? pal.sparkGold : ((s <= 3u) ? pal.sparkOrange : pal.sparkDimOrange);
                    pt.putPixel(tx, ty, tCol);
                }
            } else if (p.type != SparklerParticleType::MICRO) {
                // NEEDLE：沿速度方向 1px 尾迹
                const float spdSq = p.vx * p.vx + p.vy * p.vy;
                if (spdSq > 900.0f) {
                    const float invSpd = 1.0f / sqrtf(spdSq);
                    const int32_t tx = px - static_cast<int32_t>(roundf(p.vx * invSpd));
                    const int32_t ty = py - static_cast<int32_t>(roundf(p.vy * invSpd));
                    pt.putPixel(tx, ty, pal.sparkOrange);
                }
            }
            pt.putPixel(px, py, headCol);
        }
    }
}

void SparklerPixelRenderer::render(render::PixelCanvas& pt,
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
                                   const SparklerParticleModel& particles) {
    if (dstBuf == nullptr || dstW == 0u || dstH == 0u || scale == 0u) {
        return;
    }

    const uint16_t logicalW = static_cast<uint16_t>((dstW + scale - 1u) / scale);
    const uint16_t logicalH = static_cast<uint16_t>((dstH + scale - 1u) / scale);
    if (!pt.configure(logicalW, logicalH, scale)) {
        return;
    }

    const SparklerPixelPalette pal = SparklerPixelPalette::make(byteSwap);
    pt.clear(pal.bgDeep);

    const float invScale      = 1.0f / static_cast<float>(scale);
    const int32_t lx          = static_cast<int32_t>(roundf(coreX * invScale));
    const int32_t ly          = static_cast<int32_t>(roundf(coreY * invScale));
    const int32_t coatedStart = static_cast<int32_t>(roundf(static_cast<float>(logicalH) * 0.18f));
    const int32_t coatedEnd   = static_cast<int32_t>(roundf(static_cast<float>(logicalH) * 0.72f));

    drawRod(pt, pal, state, lx, ly, coatedStart, coatedEnd, logicalH);
    drawCore(pt, pal, state, stateElapsed, ignitingDur, fadingDur, emberDur, corePhase, flashIntensity, lx, ly);
    drawSparks(pt, pal, particles, invScale);

    pt.presentNearest(dstBuf, dstW, dstH);
}

} // namespace scene
