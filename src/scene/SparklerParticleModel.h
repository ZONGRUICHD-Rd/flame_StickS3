#pragma once
#include <stddef.h>
#include <stdint.h>
#include <M5GFX.h>

namespace scene {

/**
 * @brief 仙女棒火花粒子类型
 */
enum class SparklerParticleType : uint8_t {
    MICRO  = 0, // 微小火星：数量最多、尺寸最小、生命周期短、快速衰减
    NORMAL = 1, // 普通火花：数量适中、轨迹清晰、明显抛物线特征
    BRIGHT = 2, // 高亮火星：数量较少、偶尔随机生成、高亮度与短暂脉冲
};

/**
 * @brief 仙女棒专属火花视觉形态（在粒子生成时确定，生命周期内保持稳定）
 */
enum class SparkShape : uint8_t {
    NEEDLE    = 0, // 针状火星：占绝大多数，极细梭形/针状，头亮尾暗
    STARBURST = 1, // 星芒火星：少量点缀，3~5 个不对称尖刺
    STREAK    = 2, // 高速拖尾火星：头部锐利，尾部细长收窄变暗
};

/**
 * @brief 仙女棒独立火花粒子系统（固定容量池，零动态内存分配，deltaTime 物理更新）
 */
class SparklerParticleModel {
public:
    static constexpr size_t MAX_PARTICLES = 300;
    static constexpr size_t TRAIL_LEN     = 7;

    SparklerParticleModel();

    void reset();

    /**
     * @brief 推进粒子生成、物理运动与生命周期衰减
     * @param dtMs   帧间隔（毫秒）
     * @param coreX  燃烧核心 X 坐标（像素）
     * @param coreY  燃烧核心 Y 坐标（像素）
     * @param screenW 屏幕宽度
     * @param screenH 屏幕高度
     */
    void update(uint32_t dtMs,
                float coreX,
                float coreY,
                uint16_t screenW,
                uint16_t screenH,
                float microRateScale = 1.0f,
                float normalRateScale = 1.0f,
                float brightRateScale = 1.0f,
                float gravityX = 0.0f,
                float gravityY = 1.0f);

    /**
     * @brief 绘制所有活跃火花粒子
     */
    void draw(lgfx::LovyanGFX& dst) const;

    uint16_t activeCount() const;

    struct Particle {
        float x;
        float y;
        float vx;
        float vy;
        float life;
        float maxLife;
        float initBrightness;
        float brightness;
        float drag;
        float flickerPhase;
        float flickerSpeed;
        float pulseTime;      // 瞬态脉冲/闪光触发时刻（归一化生命周期 [0..1]）
        float trailSampleAcc; // 固定时间间隔采样累积器
        float trailX[TRAIL_LEN];
        float trailY[TRAIL_LEN];
        uint8_t trailHead;
        uint8_t trailCount;
        uint8_t size;
        SparklerParticleType type;
        SparkShape shape;
        uint8_t starSeed;     // 星芒角度与尖刺数固定种子
        bool hasTrail;
        bool burstTriggered;
        bool active;
    };

    inline const Particle* particles() const { return particles_; }

private:

    uint32_t nextRand();
    float randFloat(float minVal, float maxVal);
    int16_t allocateSlot(SparklerParticleType type);
    void spawnParticle(SparklerParticleType type, float coreX, float coreY);
    void spawnBurstCompanion(float x, float y, float baseVx, float baseVy);

    static uint16_t colorFromSpark(SparklerParticleType type, float brightness, float lifeRatio);
    static uint16_t colorFromTrail(float brightness);

    Particle particles_[MAX_PARTICLES];
    uint32_t rngState_;
    float spawnAccumMicro_;
    float spawnAccumNormal_;
    float spawnAccumBright_;
    float densityPhase_;
    float burstCooldown_;
};

} // namespace scene
