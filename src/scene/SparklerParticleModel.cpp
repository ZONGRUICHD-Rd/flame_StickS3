#include "SparklerParticleModel.h"
#include <math.h>

namespace scene {

namespace {
constexpr float kTwoPi             = 6.2831853f;
constexpr float kGravityMicro      = 140.0f; // px/s^2
constexpr float kGravityNormal     = 210.0f; // px/s^2
constexpr float kGravityBright     = 190.0f; // px/s^2
constexpr float kOffscreenMargin   = 28.0f;
constexpr float kTrailSampleDt     = 0.012f; // 约 83Hz 固定时间步长采样，拖尾更连贯
constexpr float kMaxTrailSegLenSq  = 28.0f * 28.0f;
constexpr uint8_t kMaxTrailsFrame  = 110u;   // 放宽每帧光轨上限，增强视觉暂留感
} // namespace

SparklerParticleModel::SparklerParticleModel()
    : rngState_(0x5A17C3E9u),
      spawnAccumMicro_(0.0f),
      spawnAccumNormal_(0.0f),
      spawnAccumBright_(0.0f),
      densityPhase_(0.0f),
      burstCooldown_(0.0f) {
    reset();
}

void SparklerParticleModel::reset() {
    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        particles_[i].active     = false;
        particles_[i].trailHead  = 0u;
        particles_[i].trailCount = 0u;
    }
    spawnAccumMicro_  = 0.0f;
    spawnAccumNormal_ = 0.0f;
    spawnAccumBright_ = 0.0f;
    densityPhase_     = 0.0f;
    burstCooldown_    = 0.2f;
}

uint32_t SparklerParticleModel::nextRand() {
    uint32_t x = rngState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rngState_ = x;
    return x;
}

float SparklerParticleModel::randFloat(float minVal, float maxVal) {
    const float t = static_cast<float>(nextRand() & 0x00FFFFFFu) / 16777215.0f;
    return minVal + (maxVal - minVal) * t;
}

int16_t SparklerParticleModel::allocateSlot(SparklerParticleType type) {
    size_t microCount  = 0;
    size_t normalCount = 0;
    size_t brightCount = 0;
    int16_t freeIdx    = -1;

    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        if (!particles_[i].active) {
            if (freeIdx < 0) {
                freeIdx = static_cast<int16_t>(i);
            }
        } else {
            switch (particles_[i].type) {
                case SparklerParticleType::MICRO:  ++microCount;  break;
                case SparklerParticleType::NORMAL: ++normalCount; break;
                case SparklerParticleType::BRIGHT: ++brightCount; break;
            }
        }
    }

    if (type == SparklerParticleType::BRIGHT && brightCount >= 25u) {
        return -1;
    }
    if (type == SparklerParticleType::NORMAL && normalCount >= 80u) {
        return -1;
    }
    if (type == SparklerParticleType::MICRO && microCount >= 195u) {
        return -1;
    }

    if (freeIdx >= 0) {
        return freeIdx;
    }

    int16_t oldestIdx  = -1;
    float maxLifeRatio = -1.0f;
    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        if (particles_[i].active && particles_[i].type == type && particles_[i].maxLife > 0.0f) {
            const float ratio = particles_[i].life / particles_[i].maxLife;
            if (ratio > maxLifeRatio) {
                maxLifeRatio = ratio;
                oldestIdx    = static_cast<int16_t>(i);
            }
        }
    }
    return oldestIdx;
}

void SparklerParticleModel::spawnParticle(SparklerParticleType type, float coreX, float coreY) {
    const int16_t slot = allocateSlot(type);
    if (slot < 0) {
        return;
    }

    Particle& p = particles_[slot];
    p.active         = true;
    p.type           = type;
    p.life           = 0.0f;
    p.trailHead      = 0u;
    p.trailCount     = 0u;
    p.trailSampleAcc = 0.0f;
    p.burstTriggered = false;
    p.starSeed       = static_cast<uint8_t>(nextRand() & 0xFFu);

    float angle = randFloat(0.0f, kTwoPi);
    if ((nextRand() & 0x03u) == 0u) {
        angle += randFloat(-0.35f, 0.35f);
    }

    const float spawnRadius = randFloat(0.5f, 3.2f);
    p.x = coreX + cosf(angle) * spawnRadius;
    p.y = coreY + sinf(angle) * spawnRadius;

    float speed = 80.0f;
    switch (type) {
        case SparklerParticleType::MICRO:
            speed            = randFloat(85.0f, 185.0f);
            p.maxLife        = randFloat(0.15f, 0.34f);
            p.initBrightness = randFloat(0.65f, 0.95f);
            p.drag           = randFloat(2.0f, 3.0f);
            p.size           = 1u;
            p.flickerSpeed   = randFloat(22.0f, 40.0f);
            p.pulseTime      = randFloat(0.15f, 0.35f);
            p.shape          = SparkShape::NEEDLE;
            p.hasTrail       = (randFloat(0.0f, 1.0f) < 0.35f); // 部分微小火星也带短残影，增强密集感
            break;

        case SparklerParticleType::NORMAL:
            speed            = randFloat(115.0f, 245.0f);
            p.maxLife        = randFloat(0.42f, 0.88f);
            p.initBrightness = randFloat(0.78f, 1.0f);
            p.drag           = randFloat(0.95f, 1.55f);
            p.size           = (randFloat(0.0f, 1.0f) > 0.65f) ? 2u : 1u;
            p.flickerSpeed   = randFloat(14.0f, 28.0f);
            p.pulseTime      = randFloat(0.25f, 0.65f);
            p.shape          = (randFloat(0.0f, 1.0f) < 0.30f) ? SparkShape::STREAK : SparkShape::NEEDLE;
            p.hasTrail       = (p.shape == SparkShape::STREAK) || (randFloat(0.0f, 1.0f) < 0.85f);
            break;

        case SparklerParticleType::BRIGHT: {
            speed            = randFloat(145.0f, 285.0f);
            p.maxLife        = randFloat(0.32f, 0.68f);
            p.initBrightness = 1.0f;
            p.drag           = randFloat(0.85f, 1.35f);
            p.size           = 2u;
            p.flickerSpeed   = randFloat(26.0f, 48.0f);
            p.pulseTime      = randFloat(0.18f, 0.55f);
            const float sRoll = randFloat(0.0f, 1.0f);
            if (sRoll < 0.35f) {
                p.shape = SparkShape::STARBURST;
            } else if (sRoll < 0.80f) {
                p.shape = SparkShape::STREAK;
            } else {
                p.shape = SparkShape::NEEDLE;
            }
            p.hasTrail       = (p.shape != SparkShape::STARBURST);
            break;
        }
    }

    p.vx           = cosf(angle) * speed;
    p.vy           = sinf(angle) * speed;
    p.brightness   = p.initBrightness;
    p.flickerPhase = randFloat(0.0f, kTwoPi);

    if (p.hasTrail) {
        p.trailX[0]  = p.x;
        p.trailY[0]  = p.y;
        p.trailHead  = 1u;
        p.trailCount = 1u;
    }
}

void SparklerParticleModel::spawnBurstCompanion(float x, float y, float baseVx, float baseVy) {
    const int16_t slot = allocateSlot(SparklerParticleType::MICRO);
    if (slot < 0) {
        return;
    }

    Particle& p = particles_[slot];
    p.active         = true;
    p.type           = SparklerParticleType::MICRO;
    p.life           = 0.0f;
    p.maxLife        = randFloat(0.08f, 0.14f); // 极短命伴随颗粒
    p.initBrightness = randFloat(0.85f, 1.0f);
    p.brightness     = p.initBrightness;
    p.drag           = 3.4f;
    p.size           = 1u;
    p.flickerSpeed   = 32.0f;
    p.flickerPhase   = randFloat(0.0f, kTwoPi);
    p.pulseTime      = 0.25f;
    p.hasTrail       = false;
    p.trailHead      = 0u;
    p.trailCount     = 0u;
    p.trailSampleAcc = 0.0f;
    p.burstTriggered = true;
    p.shape          = SparkShape::NEEDLE;
    p.starSeed       = static_cast<uint8_t>(nextRand() & 0xFFu);

    const float angle = randFloat(0.0f, kTwoPi);
    const float spd   = randFloat(25.0f, 60.0f);
    p.x  = x;
    p.y  = y;
    p.vx = baseVx * 0.45f + cosf(angle) * spd;
    p.vy = baseVy * 0.45f + sinf(angle) * spd;
}

void SparklerParticleModel::update(uint32_t dtMs,
                                   float coreX,
                                   float coreY,
                                   uint16_t screenW,
                                   uint16_t screenH,
                                   float microRateScale,
                                   float normalRateScale,
                                   float brightRateScale,
                                   float gravityX,
                                   float gravityY) {
    float dt = static_cast<float>(dtMs) * 0.001f;
    if (dt <= 0.0f) {
        return;
    }
    if (dt > 0.05f) {
        dt = 0.05f;
    }

    if (burstCooldown_ > 0.0f) {
        burstCooldown_ -= dt;
    }

    densityPhase_ += dt * 7.5f;
    const float densityMod = 0.85f + 0.35f * sinf(densityPhase_) + randFloat(-0.15f, 0.15f);

    spawnAccumMicro_  += dt * 320.0f * densityMod * microRateScale;
    spawnAccumNormal_ += dt * 95.0f * densityMod * normalRateScale;
    spawnAccumBright_ += dt * 22.0f * densityMod * brightRateScale;

    while (spawnAccumMicro_ >= 1.0f) {
        spawnAccumMicro_ -= 1.0f;
        spawnParticle(SparklerParticleType::MICRO, coreX, coreY);
    }
    while (spawnAccumNormal_ >= 1.0f) {
        spawnAccumNormal_ -= 1.0f;
        spawnParticle(SparklerParticleType::NORMAL, coreX, coreY);
    }
    while (spawnAccumBright_ >= 1.0f) {
        spawnAccumBright_ -= 1.0f;
        spawnParticle(SparklerParticleType::BRIGHT, coreX, coreY);
    }

    const float minX = -kOffscreenMargin;
    const float maxX = static_cast<float>(screenW) + kOffscreenMargin;
    const float minY = -kOffscreenMargin;
    const float maxY = static_cast<float>(screenH) + kOffscreenMargin;

    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        Particle& p = particles_[i];
        if (!p.active) {
            continue;
        }

        p.life += dt;
        if (p.life >= p.maxLife) {
            p.active     = false;
            p.trailCount = 0u;
            continue;
        }

        float gravity = kGravityNormal;
        if (p.type == SparklerParticleType::MICRO) {
            gravity = kGravityMicro;
        } else if (p.type == SparklerParticleType::BRIGHT) {
            gravity = kGravityBright;
        }

        const float damp     = 1.0f - p.drag * dt;
        const float safeDamp = (damp > 0.1f) ? damp : 0.1f;
        p.vx = p.vx * safeDamp + gravity * gravityX * dt;
        p.vy = p.vy * safeDamp + gravity * gravityY * dt;

        p.vx += randFloat(-18.0f, 18.0f) * dt;
        p.vy += randFloat(-12.0f, 12.0f) * dt;

        p.x += p.vx * dt;
        p.y += p.vy * dt;

        if (p.x < minX || p.x > maxX || p.y < minY || p.y > maxY) {
            p.active     = false;
            p.trailCount = 0u;
            continue;
        }

        // 固定时间步长采样历史位置，避免帧率影响光轨长度
        if (p.hasTrail) {
            p.trailSampleAcc += dt;
            if (p.trailSampleAcc >= kTrailSampleDt) {
                p.trailSampleAcc -= kTrailSampleDt;
                p.trailX[p.trailHead] = p.x;
                p.trailY[p.trailHead] = p.y;
                p.trailHead = static_cast<uint8_t>((p.trailHead + 1u) % TRAIL_LEN);
                if (p.trailCount < TRAIL_LEN) {
                    ++p.trailCount;
                }
            }
        }

        const float lifeRatio = p.life / p.maxLife;
        p.flickerPhase += p.flickerSpeed * dt;
        const float flicker = 0.85f + 0.15f * sinf(p.flickerPhase);

        float fade = 1.0f - lifeRatio;
        if (p.type == SparklerParticleType::MICRO) {
            // 快速上升至 pulseTime 达到峰值，随后快速衰减
            if (lifeRatio < p.pulseTime) {
                fade = 0.45f + 0.55f * (lifeRatio / p.pulseTime);
            } else {
                const float rem = (lifeRatio - p.pulseTime) / (1.0f - p.pulseTime);
                fade = (1.0f - rem) * (1.0f - rem);
            }
        } else if (p.type == SparklerParticleType::NORMAL) {
            // 平缓衰减 + 偶尔短暂脉冲 + 稀疏局部高亮爆点
            const float dist = fabsf(lifeRatio - p.pulseTime);
            const float pulseBoost = (dist < 0.08f) ? (0.22f * (1.0f - dist / 0.08f)) : 0.0f;
            fade = (1.0f - lifeRatio) + pulseBoost;

            if (!p.burstTriggered && burstCooldown_ <= 0.0f && lifeRatio > 0.25f && lifeRatio < 0.55f) {
                if ((nextRand() & 0xFFu) < 3u) {
                    p.burstTriggered = true;
                    burstCooldown_   = 0.28f;
                    spawnBurstCompanion(p.x, p.y, p.vx, p.vy);
                    spawnBurstCompanion(p.x, p.y, p.vx, p.vy);
                }
            }
        } else {
            // BRIGHT：短促闪光并自然回落
            const float dist = fabsf(lifeRatio - p.pulseTime);
            const float flashBoost = (dist < 0.10f) ? (0.35f * (1.0f - dist / 0.10f)) : 0.0f;
            const float baseFade   = (lifeRatio < 0.7f) ? 1.0f : (1.0f - (lifeRatio - 0.7f) / 0.3f);
            fade = baseFade + flashBoost;
        }

        p.brightness = p.initBrightness * fade * flicker;
        if (p.brightness < 0.0f) {
            p.brightness = 0.0f;
        } else if (p.brightness > 1.0f) {
            p.brightness = 1.0f;
        }
    }
}

uint16_t SparklerParticleModel::colorFromSpark(SparklerParticleType type, float brightness, float lifeRatio) {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    if (type == SparklerParticleType::BRIGHT && brightness > 0.78f && lifeRatio < 0.45f) {
        r = 255;
        g = 250;
        b = 205;
    } else if (brightness > 0.68f) {
        r = 255;
        g = 230;
        b = 105;
    } else if (brightness > 0.42f) {
        r = 255;
        g = 190;
        b = 45;
    } else if (brightness > 0.20f) {
        r = 235;
        g = 122;
        b = 18;
    } else {
        r = 165;
        g = 58;
        b = 6;
    }

    return lgfx::color565(r, g, b);
}

uint16_t SparklerParticleModel::colorFromTrail(float brightness) {
    // 光轨颜色比粒子主体更克制：金黄 -> 橙黄 -> 暗橙
    if (brightness > 0.55f) {
        return lgfx::color565(245, 175, 40);
    } else if (brightness > 0.28f) {
        return lgfx::color565(215, 110, 16);
    }
    return lgfx::color565(140, 48, 6);
}

void SparklerParticleModel::draw(lgfx::LovyanGFX& dst) const {
    const int16_t w = dst.width();
    const int16_t h = dst.height();
    uint8_t trailsDrawn = 0u;

    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        const Particle& p = particles_[i];
        if (!p.active || p.brightness <= 0.03f) {
            continue;
        }

        const int16_t px = static_cast<int16_t>(p.x + 0.5f);
        const int16_t py = static_cast<int16_t>(p.y + 0.5f);
        if (px < 0 || px >= w || py < 0 || py >= h) {
            continue;
        }

        // 先绘制锐利拖尾（头部最亮，向尾端逐渐变细变暗，增强视觉暂留感）
        if (p.hasTrail && p.trailCount >= 2u && trailsDrawn < kMaxTrailsFrame) {
            const uint8_t maxSegs = (p.shape == SparkShape::STREAK) ? 6u : ((p.type == SparklerParticleType::MICRO) ? 2u : 4u);
            const uint8_t segs    = (p.trailCount - 1u < maxSegs) ? (p.trailCount - 1u) : maxSegs;
            float prevX           = p.x;
            float prevY           = p.y;

            for (uint8_t s = 0; s < segs; ++s) {
                const uint8_t idx = static_cast<uint8_t>((p.trailHead + TRAIL_LEN - 1u - s) % TRAIL_LEN);
                const float nx    = p.trailX[idx];
                const float ny    = p.trailY[idx];
                const float dx    = nx - prevX;
                const float dy    = ny - prevY;
                if ((dx * dx + dy * dy) <= kMaxTrailSegLenSq) {
                    const float segBright = p.brightness * (0.78f - 0.11f * static_cast<float>(s));
                    if (segBright > 0.06f) {
                        dst.drawLine(static_cast<int16_t>(prevX + 0.5f),
                                     static_cast<int16_t>(prevY + 0.5f),
                                     static_cast<int16_t>(nx + 0.5f),
                                     static_cast<int16_t>(ny + 0.5f),
                                     colorFromTrail(segBright));
                    }
                }
                prevX = nx;
                prevY = ny;
            }
            ++trailsDrawn;
        }

        // 再绘制仙女棒专属锐利火花本体
        const float lifeRatio = (p.maxLife > 0.0f) ? (p.life / p.maxLife) : 1.0f;
        const uint16_t headCol = colorFromSpark(p.type, p.brightness, lifeRatio);

        if (p.shape == SparkShape::STARBURST) {
            // 星芒火星：3~5 个不对称尖刺，中心高亮
            const uint8_t spikeCount = 3u + (p.starSeed % 3u);
            const float baseAngle    = static_cast<float>(p.starSeed) * 0.0245f;
            const uint16_t spikeCol  = colorFromTrail(p.brightness * 0.80f);
            for (uint8_t k = 0; k < spikeCount; ++k) {
                const float a   = baseAngle + static_cast<float>(k) * (kTwoPi / static_cast<float>(spikeCount)) +
                                  ((k & 1u) ? 0.22f : -0.18f);
                const float len = (2.0f + static_cast<float>((p.starSeed + k * 3u) % 3u)) *
                                  (0.55f + 0.45f * p.brightness);
                const int16_t sx = px + static_cast<int16_t>(roundf(cosf(a) * len));
                const int16_t sy = py + static_cast<int16_t>(roundf(sinf(a) * len));
                dst.drawLine(px, py, sx, sy, spikeCol);
            }
            dst.drawPixel(px, py, headCol);
        } else {
            // Needle / Streak：沿实际运动方向绘制极细针状（头亮尾暗）
            const float spdSq = p.vx * p.vx + p.vy * p.vy;
            if (spdSq > 400.0f) {
                const float invSpd   = 1.0f / sqrtf(spdSq);
                const float dirX     = p.vx * invSpd;
                const float dirY     = p.vy * invSpd;
                const float needleLen = (p.shape == SparkShape::STREAK)
                    ? (4.0f + 2.5f * p.brightness)
                    : (2.0f + 1.8f * p.brightness);
                const int16_t tailX = px - static_cast<int16_t>(roundf(dirX * needleLen));
                const int16_t tailY = py - static_cast<int16_t>(roundf(dirY * needleLen));
                dst.drawLine(px, py, tailX, tailY, colorFromTrail(p.brightness * 0.72f));
            }
            dst.drawPixel(px, py, headCol);
        }
    }
}

uint16_t SparklerParticleModel::activeCount() const {
    uint16_t count = 0;
    for (size_t i = 0; i < MAX_PARTICLES; ++i) {
        if (particles_[i].active) {
            ++count;
        }
    }
    return count;
}

} // namespace scene
