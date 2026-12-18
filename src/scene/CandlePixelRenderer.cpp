#include "CandlePixelRenderer.h"
#include "CandleScene.h"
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

// 采样蜡柱侧壁固定种子的轻微自然凹凸偏移（形成柔和规律像素台阶，绝非死板矩形）
inline float sampleSideBumpPx(const float* wallPts, float vNorm) {
    const float pos = clampf(vNorm, 0.0f, 1.0f) * static_cast<float>(kCandleSidePoints - 1u);
    const size_t i0 = static_cast<size_t>(pos);
    const size_t i1 = (i0 + 1u < kCandleSidePoints) ? (i0 + 1u) : i0;
    const float f   = pos - static_cast<float>(i0);
    return lerpf(wallPts[i0], wallPts[i1], f);
}

} // namespace

CandlePixelPalette CandlePixelPalette::make(bool byteSwap) {
    CandlePixelPalette p{};
    auto pk = [byteSwap](uint8_t r, uint8_t g, uint8_t b) -> uint16_t {
        return render::PixelPalette::pack(r, g, b, byteSwap);
    };

    // 深邃暗夜底 + 温润琥珀像素光晕（纯暖调，绝不发青发灰）
    p.bgDeep          = pk(6,  10, 16);
    p.glowFar         = pk(24, 18, 16);
    p.glowMid         = pk(56, 34, 16);
    p.glowNear        = pk(98, 56, 20);

    // 温润蜡质 7 阶一体色板（严格亮度递增/递减，协调暖象牙灰调，突出圆柱体积与熔蜡层次）
    p.candleDark      = pk(64,  56,  48);  // 底部接触阴影与深凹缝
    p.candleShadow    = pk(118, 108, 92);  // 圆柱外侧背光转向影与蜡滴底影
    p.candleBase      = pk(168, 158, 136); // 圆柱侧影与中下部自然暗调
    p.candleLight     = pk(216, 206, 182); // 蜡体中央受光温润象牙白
    p.candleHighlight = pk(244, 236, 212); // 上部局部非连续奶油高光
    p.candleSssMid    = pk(246, 224, 158); // 顶部火光穿透暖蜜过渡
    p.candleSss       = pk(255, 246, 196); // 顶部火光穿透最亮暖金奶油 (SSS)

    p.waxPoolDark     = pk(168, 108, 48);  // 蜡池凹陷/烛芯周围阴影
    p.waxPoolBase     = pk(226, 166, 84);  // 液态暖琥珀蜡池主体
    p.waxPoolLight    = pk(255, 242, 188); // 液态蜡高光

    p.dripLiquid      = pk(255, 238, 192); // 流动液态蜡
    p.dripLiquidHi    = pk(255, 250, 224); // 液态湿润高光
    p.dripSolid       = pk(234, 220, 190); // 凝固乳白蜡泪
    p.dripSolidShade  = pk(152, 134, 108); // 凝固蜡泪侧影

    p.wickDark        = pk(34,  20,  14);
    p.wickBase        = pk(98,  78,  60);
    p.wickGlow        = pk(226, 74,  22);

    p.smokeDim        = pk(42,  48,  54);
    p.smokeMid        = pk(74,  80,  86);

    p.flameBlue       = pk(46,  102, 214);
    p.flame5          = render::PixelPalette::makeWarmFlame5(byteSwap);
    return p;
}

void CandlePixelRenderer::drawSmoke(render::PixelCanvas& pt,
                                    const CandlePixelPalette& pal,
                                    const CandleScene& scene,
                                    float invScale) {
    for (size_t i = 0; i < wood::SmokeWispSystem::kMaxWisps; ++i) {
        float x = 0.0f, y = 0.0f, w = 0.0f, aNorm = 0.0f;
        uint8_t seed = 0u;
        if (!scene.smokeSystem_.getWispState(i, x, y, w, aNorm, seed)) {
            continue;
        }
        const int32_t sx = static_cast<int32_t>(lroundf(x * invScale));
        const int32_t sy = static_cast<int32_t>(lroundf(y * invScale));
        const uint16_t col = (aNorm > 0.45f) ? pal.smokeMid : pal.smokeDim;
        pt.putPixel(sx, sy, col);
        if (w > 3.6f && aNorm > 0.25f) {
            const int32_t ox = ((seed & 1u) != 0u) ? 1 : -1;
            pt.putPixel(sx + ox, sy, pal.smokeDim);
            pt.putPixel(sx, sy - 1, pal.smokeDim);
        }
    }
}

void CandlePixelRenderer::drawCandleBodyAndPool(render::PixelCanvas& pt,
                                                const CandlePixelPalette& pal,
                                                const CandleScene& scene,
                                                float invScale,
                                                uint8_t scale) {
    const CandleEntity& c = scene.candle_;
    const float cxP   = c.centerX * invScale;
    const float radP  = clampf(c.radius * invScale, 4.0f, 18.0f);
    const int32_t botY = static_cast<int32_t>(lroundf(c.baseY * invScale));
    const int32_t pw   = static_cast<int32_t>(pt.width());
    const int32_t ph   = static_cast<int32_t>(pt.height());
    const bool    isLit = (c.flameIntensity > 0.08f);
    const float   lightShiftNx = clampf(scene.poolLightShiftX_ / (c.radius > 1.0f ? c.radius : 12.0f), -0.45f, 0.45f);
    const float   poolDev      = clampf(c.meltPoolLevel, 0.0f, 1.0f);

    const int32_t xSearchMin = static_cast<int32_t>(floorf(cxP - radP - 2.0f));
    const int32_t xSearchMax = static_cast<int32_t>(ceilf (cxP + radP + 2.0f));

    // 1. 顶部蜡池与融化杯口（不画成死板纯椭圆：结合 rimMeltDepth 凹陷、烛芯阴影与液面高光像素）
    for (int32_t px = xSearchMin; px <= xSearchMax; ++px) {
        if (px < 0 || px >= pw) continue;
        const float nx = (static_cast<float>(px) - cxP) / radP;
        if (fabsf(nx) > 0.96f) continue;

        const float nxClamped = clampf(nx, -1.0f, 1.0f);
        const int32_t yBack  = static_cast<int32_t>(lroundf(scene.sampleBackTopY(nxClamped) * invScale));
        const int32_t yFront = static_cast<int32_t>(lroundf(scene.sampleFrontTopY(nxClamped) * invScale));

        for (int32_t py = yBack; py <= yFront; ++py) {
            if (py < 0 || py >= ph) continue;

            if (py == yBack) {
                // 后缘杯口：微融化凹陷边界呈现暖透或暗影
                const bool edgeThin = (fabsf(nxClamped) > 0.65f);
                pt.putPixel(px, py, isLit ? (edgeThin ? pal.candleSss : pal.candleSssMid) : pal.candleShadow);
                continue;
            }

            if (!isLit || poolDev < 0.08f) {
                pt.putPixel(px, py, (fabsf(nxClamped) < 0.25f) ? pal.candleShadow : pal.candleBase);
                continue;
            }

            // 液态蜡池内部分层：烛芯周围凹陷暗区 + 琥珀液态蜡 + 随火焰偏斜的局部高光像素
            const float wickDist = fabsf(nxClamped - c.wickCurl * 0.15f);
            const bool nearWickDip = (wickDist < 0.22f) && (py == yBack + 1 || py == yFront - 1);
            const bool hiSpot = (fabsf(nxClamped - lightShiftNx) < 0.28f) && (py == yBack + 1);
            const bool secHi  = (fabsf(nxClamped - (lightShiftNx - 0.32f)) < 0.14f) && (py == yBack + 2);

            if (hiSpot || secHi) {
                pt.putPixel(px, py, pal.waxPoolLight);
            } else if (nearWickDip || fabsf(nxClamped) > 0.78f) {
                pt.putPixel(px, py, pal.waxPoolDark);
            } else {
                pt.putPixel(px, py, pal.waxPoolBase);
            }
        }
    }

    // 2. 蜡烛主体：圆柱法向体积光照 + 低频有机像素台阶边界（彻底告别纯色竖条拼接与随机噪点）
    const float bodyH = (c.remainingHeight > 2.0f) ? (c.remainingHeight * invScale) : 2.0f;
    const float scaleRatio = 2.0f / static_cast<float>(scale);
    const float seedPhase  = static_cast<float>(c.seed & 0xFFu) * 0.02454f;
    const float keyX       = -0.10f + lightShiftNx * 0.30f;

    // 底部接地暗影（打破底部被生硬截断的矩形感）
    const int32_t footHalfW = static_cast<int32_t>(lroundf(radP)) + 3;
    for (int32_t dy = 0; dy <= 2; ++dy) {
        const int32_t sy = botY + dy;
        if (sy < 0 || sy >= ph) continue;
        const int32_t span = footHalfW - dy;
        for (int32_t dx = -span; dx <= span; ++dx) {
            const int32_t sx = static_cast<int32_t>(lroundf(cxP)) + dx;
            if (sx < 0 || sx >= pw) continue;
            // 外缘做克制的错落像素收尾
            if (abs(dx) >= span - 1 && (((sx + sy * 3) & 1) != 0)) continue;
            pt.putPixel(sx, sy, (dy == 0) ? pal.candleDark : pal.glowFar);
        }
    }

    for (int32_t py = 0; py <= botY; ++py) {
        if (py < 0 || py >= ph) continue;
        const float vNorm = clampf(1.0f - static_cast<float>(botY - py) / bodyH, 0.0f, 1.0f);

        // 侧壁柔和有机起伏 + 底部轻微熔蜡堆积外扩
        const float bumpL = sampleSideBumpPx(c.sideWallL, vNorm) * invScale * 0.55f;
        const float bumpR = sampleSideBumpPx(c.sideWallR, vNorm) * invScale * 0.55f;
        const float orgL  = sinf(vNorm * 10.5f + seedPhase) * 0.42f;
        const float orgR  = cosf(vNorm * 9.5f  + seedPhase * 1.4f) * 0.42f;
        const float baseFlare = (vNorm > 0.86f) ? ((vNorm - 0.86f) / 0.14f) * (1.35f * scaleRatio) : 0.0f;

        const int32_t rowMinX = static_cast<int32_t>(lroundf(cxP - radP + bumpL + orgL - baseFlare));
        const int32_t rowMaxX = static_cast<int32_t>(lroundf(cxP + radP + bumpR + orgR + baseFlare));
        const float   rowHalfW = (rowMaxX > rowMinX) ? (0.5f * static_cast<float>(rowMaxX - rowMinX)) : radP;
        const float   rowMidX  = 0.5f * static_cast<float>(rowMinX + rowMaxX);

        for (int32_t px = rowMinX; px <= rowMaxX; ++px) {
            if (px < 0 || px >= pw) continue;
            const float nx = clampf((static_cast<float>(px) - rowMidX) / rowHalfW, -1.0f, 1.0f);
            const float absNx = fabsf(nx);

            // 顶部椭圆形圆润收角 + 底部柔和弧形接触边
            const int32_t topCorner = (absNx > 0.84f) ? 1 : 0;
            const int32_t yTop = static_cast<int32_t>(lroundf(scene.sampleFrontTopY(nx) * invScale)) + topCorner;
            const int32_t yBot = botY - ((absNx > 0.82f) ? 1 : 0);
            if (py < yTop || py > yBot) continue;

            const int32_t depthFromTop = py - yTop;

            // 顶部有机波浪形熔蜡领口深度（随固定种子形成 3 处自然垂坠波谷，打破平直顶切线）
            const float collarWave =
                1.8f
                + 1.6f * expf(-((nx + 0.48f) * (nx + 0.48f)) * 9.5f)
                + 2.4f * expf(-((nx - 0.06f) * (nx - 0.06f)) * 11.0f)
                + 1.5f * expf(-((nx - 0.54f) * (nx - 0.54f)) * 10.0f)
                + 0.45f * sinf(nx * 7.5f + seedPhase);
            const int32_t collarDepth = static_cast<int32_t>(lroundf(collarWave * scaleRatio));

            // 顶部熔蜡领口渲染：最顶缘暖金透光 -> 领口内暖蜡 -> 领口下缘 1px 柔和折痕阴影
            if (depthFromTop == 0) {
                pt.putPixel(px, py, isLit ? ((absNx < 0.72f) ? pal.candleSss : pal.candleSssMid) : pal.candleLight);
                continue;
            }
            if (depthFromTop < collarDepth) {
                if (isLit) {
                    const bool nearEdge = (absNx > 0.78f);
                    pt.putPixel(px, py, nearEdge ? pal.candleBase : ((depthFromTop <= 1) ? pal.candleSss : pal.candleSssMid));
                } else {
                    pt.putPixel(px, py, (absNx > 0.72f) ? pal.candleBase : pal.candleLight);
                }
                continue;
            }
            if (depthFromTop == collarDepth && bodyH > 8.0f) {
                // 熔蜡领口正下方 1px 阴影折痕，立刻建立像素画立体层叠感
                pt.putPixel(px, py, (absNx > 0.62f) ? pal.candleShadow : pal.candleBase);
                continue;
            }

            // 底部接触阴影弧线
            if (py == yBot) {
                pt.putPixel(px, py, (absNx > 0.58f) ? pal.candleDark : pal.candleShadow);
                continue;
            }

            // 圆柱表面法向光照模型：中央饱满受光 -> 左右两侧对称自然转暗 -> 随高度柔和衰减
            const float cyl = sqrtf(clampf(1.0f - nx * nx, 0.0f, 1.0f));
            const float dirWrap = 0.86f + 0.14f * clampf(1.0f - fabsf(nx - keyX), 0.0f, 1.0f);
            const float vertLit = isLit ? (1.0f - vNorm * 0.42f) : (0.56f - vNorm * 0.22f);

            // 确定性低频有机波扰动：使明暗分界自然呈不规则像素台阶，绝无笔直竖条纹，也无随机噪点
            const float stepWave =
                sinf(vNorm * 13.5f + nx * 3.0f + seedPhase) * 0.075f +
                cosf(vNorm * 21.0f - nx * 4.2f + seedPhase * 1.7f) * 0.040f;

            const float illum = clampf(cyl * dirWrap * (0.36f + 0.68f * vertLit) + stepWave, 0.0f, 1.0f);

            // 外侧 1px 轮廓柔和转暗（遵循圆柱转折，不画死黑边框）
            if (px == rowMinX || px == rowMaxX) {
                pt.putPixel(px, py, (isLit && vNorm < 0.25f) ? pal.candleBase : pal.candleShadow);
                continue;
            }

            // 映射为有限离散像素色阶（高光仅分布于上部局部，不贯穿全柱）
            if (isLit && illum > 0.82f && vNorm < 0.46f) {
                pt.putPixel(px, py, pal.candleHighlight);
            } else if (illum > 0.55f) {
                pt.putPixel(px, py, pal.candleLight);
            } else if (illum > 0.34f) {
                pt.putPixel(px, py, pal.candleBase);
            } else {
                pt.putPixel(px, py, pal.candleShadow);
            }
        }
    }

    // 3. 烛身表面克制的凝固蜡滴浮雕（3 处固定种子 U 形微浮雕 + 局部暖反光点，还原精致 16-bit 蜡质感）
    if (bodyH > 16.0f) {
        const float relNx[3] = { -0.32f,  0.34f, -0.22f };
        const float relV[3]  = {  0.30f,  0.48f,  0.68f };

        for (int i = 0; i < 3; ++i) {
            const float jx = (static_cast<float>((c.seed >> (i * 4)) & 3u) - 1.5f) * 0.04f;
            const float nx = clampf(relNx[i] + jx, -0.62f, 0.62f);
            const int32_t rx = static_cast<int32_t>(lroundf(cxP + nx * radP));
            const int32_t ry = botY - static_cast<int32_t>(lroundf((1.0f - relV[i]) * bodyH));
            if (rx <= 1 || rx >= pw - 2 || ry <= 2 || ry >= botY - 3) continue;

            // U 形底部微阴影托底（2~3px 柔和弧形暗影）
            pt.putPixel(rx - 1, ry,     pal.candleBase);
            pt.putPixel(rx - 1, ry + 1, pal.candleShadow);
            pt.putPixel(rx,     ry + 1, pal.candleShadow);
            pt.putPixel(rx + 1, ry,     pal.candleBase);

            // 蜡滴内部 1px 非连续暖高光（靠近火焰的上部蜡滴带微暖透光）
            if (isLit) {
                pt.putPixel(rx, ry, (i == 0) ? pal.candleSssMid : pal.candleHighlight);
            } else {
                pt.putPixel(rx, ry, pal.candleLight);
            }
        }
    }
}

void CandlePixelRenderer::drawWaxDrips(render::PixelCanvas& pt,
                                       const CandlePixelPalette& pal,
                                       const CandleScene& scene,
                                       float invScale) {
    const CandleEntity& c = scene.candle_;
    const float cxP   = c.centerX * invScale;
    const float radP  = clampf(c.radius * invScale, 4.0f, 18.0f);
    const int32_t botY = static_cast<int32_t>(lroundf(c.baseY * invScale));

    for (size_t i = 0; i < kMaxWaxDrips; ++i) {
        const WaxDrip& d = scene.drips_[i];
        if (!d.active || d.nodeCount < 2u) continue;

        const bool isLiquid = (d.state == WaxDripState::LIQUID);
        const uint16_t mainCol  = isLiquid ? pal.dripLiquid : pal.dripSolid;
        const uint16_t shadeCol = isLiquid ? pal.candleSssMid : pal.dripSolidShade;

        for (uint8_t n = 0; n + 1u < d.nodeCount; ++n) {
            const int32_t x0 = static_cast<int32_t>(lroundf(d.pathX[n] * invScale));
            const int32_t y0 = static_cast<int32_t>(lroundf(d.pathY[n] * invScale));
            const int32_t x1 = static_cast<int32_t>(lroundf(d.pathX[n + 1u] * invScale));
            const int32_t y1 = static_cast<int32_t>(lroundf(d.pathY[n + 1u] * invScale));
            const int32_t steps = (abs(y1 - y0) > abs(x1 - x0)) ? abs(y1 - y0) : abs(x1 - x0);
            const int32_t cnt = (steps > 0) ? steps : 1;

            for (int32_t s = 0; s <= cnt; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(cnt);
                const int32_t px = static_cast<int32_t>(lroundf(static_cast<float>(x0) + static_cast<float>(x1 - x0) * t));
                const int32_t py = static_cast<int32_t>(lroundf(static_cast<float>(y0) + static_cast<float>(y1 - y0) * t));
                if (fabsf(static_cast<float>(px) - cxP) >= radP - 0.5f || py >= botY) continue;

                pt.putPixel(px, py, mainCol);
                // 依据固定种子与流痕宽度产生自然不规则宽窄与 1px 立体侧阴影（非垂直色条）
                const bool bulge = (d.width > 2.0f) && (((py + static_cast<int32_t>(d.seed)) % 3) != 0);
                if (bulge && static_cast<float>(px + 1) - cxP < radP - 0.6f) {
                    pt.putPixel(px + 1, py, shadeCol);
                }
            }
        }

        // 蜡滴底部圆润垂滴头（液态带湿润高光，固态带底部阴影）
        const int32_t hx = static_cast<int32_t>(lroundf(d.headX * invScale));
        const int32_t hy = static_cast<int32_t>(lroundf(d.headY * invScale));
        if (fabsf(static_cast<float>(hx) - cxP) < radP - 0.5f && hy + 1 < botY) {
            pt.putPixel(hx, hy, isLiquid ? pal.dripLiquidHi : mainCol);
            pt.putPixel(hx, hy + 1, shadeCol);
        }
    }
}

void CandlePixelRenderer::drawWick(render::PixelCanvas& pt,
                                   const CandlePixelPalette& pal,
                                   const CandleScene& scene,
                                   float invScale,
                                   int32_t& outTipX,
                                   int32_t& outTipY) {
    float wickBx = 0.0f, wickBy = 0.0f, wickTx = 0.0f, wickTy = 0.0f;
    scene.computeWickTip(wickBx, wickBy, wickTx, wickTy);

    const int32_t wbx = static_cast<int32_t>(lroundf(wickBx * invScale));
    const int32_t wby = static_cast<int32_t>(lroundf(wickBy * invScale));
    const int32_t wtx = static_cast<int32_t>(lroundf(wickTx * invScale));
    const int32_t wty = static_cast<int32_t>(lroundf(wickTy * invScale));
    outTipX = wtx;
    outTipY = wty;

    // 先绘制底层主体，再覆盖上半段焦黑炭化与顶端余热（呈现弯曲与焦黑分层，而非简单黑直线）
    render::PixelGeometry::drawLine(pt, wbx, wby, wtx, wty, pal.wickBase);
    if (scene.candle_.wickCharProgress > 0.18f) {
        const int32_t midX = (wbx + wtx) / 2;
        const int32_t midY = (wby + wty) / 2;
        render::PixelGeometry::drawLine(pt, midX, midY, wtx, wty, pal.wickDark);
    }
    if (scene.candle_.wickGlow > 0.25f) {
        pt.putPixel(wtx, wty, pal.wickGlow);
    }
}

void CandlePixelRenderer::render(render::PixelCanvas& pt,
                                 uint16_t* dstBuf,
                                 uint16_t dstW,
                                 uint16_t dstH,
                                 uint8_t scale,
                                 bool byteSwap,
                                 const flame::FlameEngine& engine,
                                 const CandleScene& scene) {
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

    const CandlePixelPalette pal = CandlePixelPalette::make(byteSwap);
    const float invScale = 1.0f / static_cast<float>(effScale);

    float wickBx = 0.0f, wickBy = 0.0f, wickTx = 0.0f, wickTy = 0.0f;
    scene.computeWickTip(wickBx, wickBy, wickTx, wickTy);

    // 1. 深邃夜色底 + 复用 Foundation 2x2 棋盘格柔和暖晕
    pt.clear(pal.bgDeep);
    const float glowAmp = clampf(scene.candle_.flameIntensity * 0.92f + scene.candle_.wickGlow * 0.22f, 0.0f, 1.10f);
    const float gx = (wickTx + scene.buoyX_ * 12.0f) * invScale;
    const float gy = (wickTy + scene.buoyY_ * 16.0f) * invScale;
    const float maxR = (20.0f + glowAmp * 13.0f) * (2.0f / static_cast<float>(effScale));
    render::PixelColorMapper::drawPixelWarmGlow(pt, gx, gy, maxR, glowAmp,
                                                pal.glowFar, pal.glowMid, pal.glowNear);

    // 2. 熄灭后轻烟
    drawSmoke(pt, pal, scene, invScale);

    // 3. 蜡烛主体、不规则融化蜡池与蜡泪
    drawCandleBodyAndPool(pt, pal, scene, invScale, effScale);
    drawWaxDrips(pt, pal, scene, invScale);

    // 4. 弯曲炭化像素烛芯
    int32_t tipX = 0, tipY = 0;
    drawWick(pt, pal, scene, invScale, tipX, tipY);

    // 5. 复用 Foundation 渲染柔和像素烛焰（直接消费 FlameEngine 唯一模拟场）
    if (scene.candle_.state != CandleState::UNLIT && scene.candle_.flameIntensity > 0.04f) {
        render::PixelColorMapper::renderFlameField5(pt, engine.field(), pal.flame5);
        // 根部克制靛青火心 + 重绘顶端焦黑烛芯防吞没
        if (scene.candle_.flameIntensity > 0.28f) {
            pt.putPixel(tipX - 1, tipY + 1, pal.flameBlue);
            pt.putPixel(tipX + 1, tipY + 1, pal.flameBlue);
            pt.putPixel(tipX,     tipY,     pal.wickDark);
        }
    }

    // 6. 严格整数倍最近邻输出
    pt.presentNearest(dstBuf, dstW, dstH);
}

} // namespace scene
