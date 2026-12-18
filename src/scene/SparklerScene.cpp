#include "SparklerScene.h"
#include "SparklerPixelRenderer.h"
#include "../flame/FlameEngine.h"
#include <math.h>

namespace scene {

namespace {
constexpr float kCoreXRatio     = 0.50f;
constexpr float kRodTopRatio    = 0.18f; // 金属杆顶端位置比例（约 y=43）
constexpr float kRodBurnEndRatio = 0.72f; // 燃烧终点位置比例（约 y=173，涂层长约 130px，手柄约 66px）
} // namespace

SparklerScene::SparklerScene()
    : state_(SparklerState::UNLIT),
      stateElapsed_(0.0f),
      progress_(0.0f),
      corePhase_(0.0f),
      flashTimer_(0.25f),
      flashIntensity_(0.0f),
      smoothGravityX_(0.0f),
      smoothGravityY_(1.0f),
      rngState_(0x9E3779B9u) {
    static constexpr float kInitOffsets[kHotspotCount][2] = {
        {-2.0f, -1.5f}, {2.0f, -1.0f}, {-1.5f, 1.5f}, {1.5f, 1.5f}
    };
    for (size_t i = 0; i < kHotspotCount; ++i) {
        hotspots_[i] = {kInitOffsets[i][0], kInitOffsets[i][1], static_cast<float>(i) * 1.57f, 5.5f + static_cast<float>(i) * 2.3f, 0.6f};
    }
}

void SparklerScene::resetForIgnition() {
    particles_.reset();
    state_          = SparklerState::IGNITING;
    stateElapsed_   = 0.0f;
    progress_       = 0.0f;
    corePhase_      = 0.0f;
    flashTimer_     = 0.18f;
    flashIntensity_ = 0.0f;
}

void SparklerScene::enter(SceneContext& ctx) {
    (void)ctx;
    // 保持当前燃烧状态，不自动重置或重新点燃
}

void SparklerScene::exit(SceneContext& ctx) {
    (void)ctx;
    // 切换离开时保存当前燃烧状态与进度
}

void SparklerScene::onOrientationChanged(SceneContext& ctx, uint16_t width, uint16_t height) {
    (void)ctx;
    (void)width;
    (void)height;
}

void SparklerScene::onBtnAClick(SceneContext& ctx) {
    (void)ctx;
    if (state_ == SparklerState::UNLIT || state_ == SparklerState::EXTINGUISHED) {
        resetForIgnition();
    }
}

float SparklerScene::computeCoreY(uint16_t screenH) const {
    const float topY = static_cast<float>(screenH) * kRodTopRatio;
    const float endY = static_cast<float>(screenH) * kRodBurnEndRatio;
    return topY + (endY - topY) * progress_;
}

void SparklerScene::update(SceneContext& ctx, uint32_t dtMs) {
    float dt = static_cast<float>(dtMs) * 0.001f;
    if (dt <= 0.0f) {
        return;
    }
    if (dt > 0.05f) {
        dt = 0.05f;
    }

    corePhase_    += dt * 12.0f;
    stateElapsed_ += dt;

    // 推进生命周期状态机与整体燃烧进度
    float microScale  = 0.0f;
    float normalScale = 0.0f;
    float brightScale = 0.0f;

    switch (state_) {
        case SparklerState::UNLIT:
            progress_ = 0.0f;
            break;

        case SparklerState::IGNITING: {
            const float t = stateElapsed_ / burnCfg_.ignitingDurationSec;
            if (t >= 1.0f) {
                state_        = SparklerState::BURNING;
                stateElapsed_ = 0.0f;
                microScale    = 1.0f;
                normalScale   = 1.0f;
                brightScale   = 1.0f;
            } else {
                // 渐进点燃：火花生成率由低到高平滑爬升
                microScale  = t * t;
                normalScale = (t > 0.25f) ? ((t - 0.25f) / 0.75f) : 0.0f;
                brightScale = (t > 0.55f) ? ((t - 0.55f) / 0.45f) * 0.6f : 0.0f;
            }
            break;
        }

        case SparklerState::BURNING: {
            const float t = stateElapsed_ / burnCfg_.burningDurationSec;
            if (t >= 1.0f) {
                state_        = SparklerState::FADING;
                stateElapsed_ = 0.0f;
                progress_     = 0.85f;
            } else {
                progress_ = t * 0.85f;
            }
            microScale  = 1.0f;
            normalScale = 1.0f;
            brightScale = 1.0f;
            break;
        }

        case SparklerState::FADING: {
            const float t = stateElapsed_ / burnCfg_.fadingDurationSec;
            if (t >= 1.0f) {
                state_        = SparklerState::EMBER;
                stateElapsed_ = 0.0f;
                progress_     = 1.0f;
            } else {
                progress_   = 0.85f + t * 0.15f;
                // 不同粒子类型具有不同衰减规律
                microScale  = (1.0f - t) * (1.0f - t * 0.5f);
                normalScale = (1.0f - t) * (1.0f - t);
                brightScale = (t < 0.5f) ? (1.0f - t * 2.0f) * 0.5f : 0.0f;
            }
            break;
        }

        case SparklerState::EMBER: {
            progress_ = 1.0f;
            const float t = stateElapsed_ / burnCfg_.emberDurationSec;
            if (t >= 1.0f) {
                state_        = SparklerState::EXTINGUISHED;
                stateElapsed_ = 0.0f;
            } else {
                // 余烬阶段偶尔产生一两颗微弱火星
                microScale  = (1.0f - t) * 0.06f;
                normalScale = 0.0f;
                brightScale = 0.0f;
            }
            break;
        }

        case SparklerState::EXTINGUISHED:
            progress_ = 1.0f;
            break;
    }

    // 更新局部活跃热点
    size_t peakIdx = 0;
    float peakVal  = -1.0f;
    for (size_t i = 0; i < kHotspotCount; ++i) {
        hotspots_[i].phase += dt * hotspots_[i].speed;
        const float wave = 0.5f + 0.5f * sinf(hotspots_[i].phase);
        hotspots_[i].intensity = 0.35f + 0.65f * wave;
        if (hotspots_[i].intensity > peakVal) {
            peakVal = hotspots_[i].intensity;
            peakIdx = i;
        }
    }

    flashTimer_ -= dt;
    if (flashTimer_ <= 0.0f) {
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        const float r = static_cast<float>(rngState_ & 0xFFFFu) / 65535.0f;
        flashTimer_     = 0.14f + r * 0.42f;
        flashIntensity_ = (r > 0.42f) ? (0.55f + r * 0.45f) : 0.0f;
    } else if (flashIntensity_ > 0.0f) {
        flashIntensity_ -= dt * 5.2f;
        if (flashIntensity_ < 0.0f) {
            flashIntensity_ = 0.0f;
        }
    }

    // 每帧统一获取一次屏幕坐标系重力向量，限幅并轻量平滑，不影响燃烧核心与生命周期
    float targetGx = ctx.imuReady ? ctx.gravityX : 0.0f;
    float targetGy = ctx.imuReady ? ctx.gravityY : 1.0f;
    if (targetGx < -1.1f) targetGx = -1.1f;
    if (targetGx >  1.1f) targetGx =  1.1f;
    if (targetGy < -1.1f) targetGy = -1.1f;
    if (targetGy >  1.1f) targetGy =  1.1f;

    const float alpha = 1.0f - expf(-10.0f * dt);
    smoothGravityX_ += (targetGx - smoothGravityX_) * alpha;
    smoothGravityY_ += (targetGy - smoothGravityY_) * alpha;

    const float coreX = static_cast<float>(ctx.screenWidth) * kCoreXRatio;
    const float coreY = computeCoreY(ctx.screenHeight);
    const float emitX = coreX + hotspots_[peakIdx].offsetX * 0.65f;
    const float emitY = coreY + hotspots_[peakIdx].offsetY * 0.65f;

    particles_.update(dtMs,
                      emitX,
                      emitY,
                      ctx.screenWidth,
                      ctx.screenHeight,
                      microScale,
                      normalScale,
                      brightScale,
                      smoothGravityX_,
                      smoothGravityY_);
}

void SparklerScene::drawSparklerRod(lgfx::LovyanGFX& dst, int16_t coreX, int16_t coreY, uint16_t screenH) const {
    const int16_t coatedStartY   = static_cast<int16_t>(static_cast<float>(screenH) * kRodTopRatio);
    const int16_t coatedEndY     = static_cast<int16_t>(static_cast<float>(screenH) * kRodBurnEndRatio);
    const int16_t bareHandleEndY = static_cast<int16_t>(screenH) - 1;
    if (coatedStartY >= bareHandleEndY) {
        return;
    }

    // A. Coated Section（药剂涂层区域：coatedStartY .. coatedEndY，5px 宽，明显粗于底部铁丝）
    // 1. 已燃烧区域（coatedStartY .. coreY - 2）：黑灰/深棕粗糙烧蚀残留 + 刚经历燃烧的余热发红渐变
    const int16_t burntEnd = (coreY - 2 < coatedEndY) ? (coreY - 2) : coatedEndY;
    if (state_ != SparklerState::UNLIT && burntEnd >= coatedStartY) {
        const float afterglowScale = (state_ == SparklerState::EXTINGUISHED)
            ? 0.0f
            : ((state_ == SparklerState::EMBER) ? (0.45f * (1.0f - stateElapsed_ / burnCfg_.emberDurationSec)) : 1.0f);
        constexpr int16_t kAfterglowLen = 28;

        for (int16_t y = coatedStartY; y <= burntEnd; ++y) {
            const uint32_t h   = static_cast<uint32_t>(y) * 2654435761u;
            const int8_t grain = static_cast<int8_t>((h >> 24) & 0x07u) - 3;
            uint8_t r = static_cast<uint8_t>(26 + grain);
            uint8_t g = static_cast<uint8_t>(21 + grain);
            uint8_t b = static_cast<uint8_t>(18 + grain);

            const int16_t dist = burntEnd - y;
            float heat = 0.0f;
            if (afterglowScale > 0.02f && dist < kAfterglowLen) {
                const float t = 1.0f - static_cast<float>(dist) / static_cast<float>(kAfterglowLen);
                heat = t * t * afterglowScale;
                r = static_cast<uint8_t>(r + heat * 215.0f);
                g = static_cast<uint8_t>(g + heat * heat * 78.0f);
                b = static_cast<uint8_t>(b + heat * 4.0f);
            }

            dst.drawPixel(coreX,     y, lgfx::color565(r, g, b));
            dst.drawPixel(coreX - 1, y, lgfx::color565(static_cast<uint8_t>(20 + heat * 145.0f),
                                                       static_cast<uint8_t>(17 + heat * heat * 35.0f), 15));
            dst.drawPixel(coreX + 1, y, lgfx::color565(static_cast<uint8_t>(22 + heat * 155.0f),
                                                       static_cast<uint8_t>(18 + heat * heat * 38.0f), 16));
            dst.drawPixel(coreX - 2, y, lgfx::color565(static_cast<uint8_t>(14 + heat * 75.0f), 12, 11));
            dst.drawPixel(coreX + 2, y, lgfx::color565(static_cast<uint8_t>(15 + heat * 80.0f), 13, 12));
        }
    }

    // 2. 未燃烧涂层区域（unburntStart .. coatedEndY）：5px 宽灰银色 + 细微颗粒质感
    const int16_t unburntStart = (state_ == SparklerState::UNLIT) ? coatedStartY : (coreY + 3);
    if (unburntStart <= coatedEndY) {
        for (int16_t y = unburntStart; y <= coatedEndY; ++y) {
            const uint32_t h = static_cast<uint32_t>(y) * 2246822519u;
            const int8_t grain = static_cast<int8_t>((h >> 24) & 0x0Fu) - 7;
            const uint8_t baseR = static_cast<uint8_t>(92 + grain);
            const uint8_t baseG = static_cast<uint8_t>(96 + grain);
            const uint8_t baseB = static_cast<uint8_t>(102 + grain);
            dst.drawPixel(coreX - 2, y, lgfx::color565(baseR - 36, baseG - 36, baseB - 34));
            dst.drawPixel(coreX - 1, y, lgfx::color565(baseR - 18, baseG - 18, baseB - 16));
            dst.drawPixel(coreX,     y, lgfx::color565(baseR, baseG, baseB));
            dst.drawPixel(coreX + 1, y, lgfx::color565(baseR + 12, baseG + 12, baseB + 10));
            dst.drawPixel(coreX + 2, y, lgfx::color565(baseR - 24, baseG - 24, baseB - 22));
        }
    }

    // 3. 正在燃烧前沿（紧邻 coreY 下方局部暗红/橙红高温）
    if (state_ != SparklerState::UNLIT && state_ != SparklerState::EXTINGUISHED) {
        const float heatFactor = (state_ == SparklerState::EMBER) ? 0.35f : 1.0f;
        const int16_t heatLen  = 8;
        for (int16_t i = 0; i < heatLen && (coreY + 3 + i) <= coatedEndY; ++i) {
            const float t  = (1.0f - static_cast<float>(i) / static_cast<float>(heatLen)) * heatFactor;
            const float t2 = t * t;
            const uint8_t r = static_cast<uint8_t>(90 + t2 * 135.0f);
            const uint8_t g = static_cast<uint8_t>(72 + t2 * 45.0f);
            const uint8_t b = static_cast<uint8_t>(55 - t2 * 38.0f);
            dst.drawPixel(coreX, coreY + 3 + i, lgfx::color565(r, g, b));
        }
    }

    // B. Bare Handle（裸露金属手柄：coatedEndY + 1 .. bareHandleEndY，细金属丝，不参与燃烧）
    const int16_t handleStartY = coatedEndY + 1;
    if (handleStartY <= bareHandleEndY) {
        const int16_t handleLen = bareHandleEndY - handleStartY + 1;
        dst.drawFastVLine(coreX,     handleStartY, handleLen, lgfx::color565(76, 82, 90));
        dst.drawFastVLine(coreX + 1, handleStartY, handleLen, lgfx::color565(122, 128, 136));
    }
}

void SparklerScene::drawSparklerCore(lgfx::LovyanGFX& dst, int16_t coreX, int16_t coreY) const {
    if (state_ == SparklerState::UNLIT || state_ == SparklerState::EXTINGUISHED) {
        return;
    }

    if (state_ == SparklerState::EMBER) {
        // 余烬阶段：小面积暗红色余烬，微弱脉动
        const float t     = stateElapsed_ / burnCfg_.emberDurationSec;
        const float fade  = (t < 1.0f) ? (1.0f - t) : 0.0f;
        const float pulse = 0.65f + 0.35f * sinf(corePhase_ * 0.6f);
        const uint8_t r   = static_cast<uint8_t>(165.0f * fade * pulse);
        const uint8_t g   = static_cast<uint8_t>(38.0f * fade * pulse);
        const uint8_t b   = static_cast<uint8_t>(8.0f * fade * pulse);
        if (r > 12u) {
            dst.fillRect(coreX - 1, coreY - 1, 2, 2, lgfx::color565(r, g, b));
        }
        return;
    }

    float scale = 1.0f;
    if (state_ == SparklerState::IGNITING) {
        scale = 0.35f + 0.65f * (stateElapsed_ / burnCfg_.ignitingDurationSec);
    } else if (state_ == SparklerState::FADING) {
        scale = 1.0f - 0.55f * (stateElapsed_ / burnCfg_.fadingDurationSec);
    }

    const float pulse = 0.88f + 0.12f * sinf(corePhase_);
    const int16_t maxR = static_cast<int16_t>(roundf(7.0f * scale));

    // 1. 无硬边不规则径向渐变（纯白 -> 亮黄 -> 金黄 -> 橙黄），消除圆形生硬感
    for (int16_t dy = -maxR; dy <= maxR; ++dy) {
        for (int16_t dx = -maxR; dx <= maxR; ++dx) {
            const float dist = sqrtf(static_cast<float>(dx * dx + dy * dy));
            const float ang  = atan2f(static_cast<float>(dy), static_cast<float>(dx));
            const float wobble = 1.0f + 0.22f * sinf(ang * 3.0f + corePhase_) + 0.14f * cosf(ang * 5.0f - corePhase_ * 1.4f);
            const float normR  = dist / (static_cast<float>(maxR) * wobble);
            if (normR >= 1.0f) {
                continue;
            }
            const float intensity = (1.0f - normR) * (1.0f - normR);
            if (intensity > 0.68f) {
                dst.drawPixel(coreX + dx, coreY + dy, lgfx::color565(255, 250, 210));
            } else if (intensity > 0.40f) {
                dst.drawPixel(coreX + dx, coreY + dy, lgfx::color565(255, static_cast<uint8_t>(225 + 25 * pulse), 115));
            } else if (intensity > 0.18f) {
                dst.drawPixel(coreX + dx, coreY + dy, lgfx::color565(255, 185, 42));
            } else if (intensity > 0.07f) {
                dst.drawPixel(coreX + dx, coreY + dy, lgfx::color565(220, 110, 16));
            }
        }
    }
}

void SparklerScene::render(SceneContext& ctx) {
    if (ctx.canvas == nullptr) {
        return;
    }

    const float coreXf = static_cast<float>(ctx.screenWidth) * kCoreXRatio;
    const float coreYf = computeCoreY(ctx.screenHeight);

    if (ctx.pixelMode && ctx.pixelTarget != nullptr) {
        uint16_t* dstBuf   = static_cast<uint16_t*>(ctx.canvas->getBuffer());
        const uint16_t w   = static_cast<uint16_t>(ctx.canvas->width());
        const uint16_t h   = static_cast<uint16_t>(ctx.canvas->height());
        const bool swapped = (ctx.engine != nullptr) ? ctx.engine->palette().byteSwap() : true;
        SparklerPixelRenderer::render(*ctx.pixelTarget,
                                      dstBuf,
                                      w,
                                      h,
                                      2u,
                                      swapped,
                                      state_,
                                      stateElapsed_,
                                      burnCfg_.ignitingDurationSec,
                                      burnCfg_.fadingDurationSec,
                                      burnCfg_.emberDurationSec,
                                      corePhase_,
                                      flashIntensity_,
                                      coreXf,
                                      coreYf,
                                      particles_);
        return;
    }

    lgfx::LovyanGFX& dst = *ctx.canvas;
    dst.fillScreen(0x0000);

    const int16_t coreX = static_cast<int16_t>(coreXf);
    const int16_t coreY = static_cast<int16_t>(roundf(coreYf));

    drawSparklerRod(dst, coreX, coreY, ctx.screenHeight);
    drawSparklerCore(dst, coreX, coreY);
    particles_.draw(dst);
}

} // namespace scene
