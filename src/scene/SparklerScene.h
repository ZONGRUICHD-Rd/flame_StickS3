#pragma once
#include <stdint.h>
#include "BaseScene.h"
#include "SparklerParticleModel.h"

namespace scene {

/**
 * @brief 仙女棒燃烧生命周期状态机
 */
enum class SparklerState : uint8_t {
    UNLIT        = 0, // 未点燃：暗色金属杆，无火花
    IGNITING     = 1, // 点燃阶段：核心渐亮，火花由少到多
    BURNING      = 2, // 稳定燃烧：燃烧端沿金属杆向下推进，密集火花
    FADING       = 3, // 燃烧衰减：生成率与核心尺寸逐渐降低
    EMBER        = 4, // 余烬阶段：暗红色微弱脉动余烬，偶发微弱火星
    EXTINGUISHED = 5, // 完全熄灭：核心熄灭，等待 BtnA 重新点燃
};

/**
 * @brief 仙女棒生命周期时间参数配置（秒）
 */
struct SparklerBurnConfig {
    float ignitingDurationSec = 0.85f;
    float burningDurationSec  = 18.0f;
    float fadingDurationSec   = 3.2f;
    float emberDurationSec    = 4.0f;
};

/**
 * @brief 仙女棒场景 P4：燃烧生命周期与自然熄灭（竖屏 135x240）
 */
class SparklerScene : public BaseScene {
public:
    SparklerScene();

    const char* name() const override { return "SparklerScene"; }

    void enter(SceneContext& ctx) override;
    void exit(SceneContext& ctx) override;
    void update(SceneContext& ctx, uint32_t dtMs) override;
    void render(SceneContext& ctx) override;
    void onOrientationChanged(SceneContext& ctx, uint16_t width, uint16_t height) override;
    void onBtnAClick(SceneContext& ctx) override;

private:
    static constexpr size_t kHotspotCount = 4;

    struct CoreHotspot {
        float offsetX;
        float offsetY;
        float phase;
        float speed;
        float intensity;
    };

    void resetForIgnition();
    float computeCoreY(uint16_t screenH) const;
    void drawSparklerRod(lgfx::LovyanGFX& dst, int16_t coreX, int16_t coreY, uint16_t screenH) const;
    void drawSparklerCore(lgfx::LovyanGFX& dst, int16_t coreX, int16_t coreY) const;

    SparklerParticleModel particles_;
    SparklerBurnConfig    burnCfg_;
    SparklerState         state_;
    float                 stateElapsed_;
    float                 progress_; // 整体燃烧进度 [0.0 .. 1.0]

    CoreHotspot           hotspots_[kHotspotCount];
    float                 corePhase_;
    float                 flashTimer_;
    float                 flashIntensity_;
    float                 smoothGravityX_;
    float                 smoothGravityY_;
    uint32_t              rngState_;
};

} // namespace scene
