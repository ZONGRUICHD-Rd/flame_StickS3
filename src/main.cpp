#include <M5Cardputer.h>
#include <esp_log.h>
#include <math.h>
#include "config.h"
#include "flame/FlameEngine.h"
#include "interaction/AmbientSoundAnalyzer.h"
#include "interaction/FireStateController.h"
#include "atmosphere/FireBreathingController.h"
#include "atmosphere/FireLightingSystem.h"
#include "audio/SoundEffectPlayer.h"
#include "render/PixelRenderTarget.h"
#include "scene/SceneManager.h"
#include "scene/FireplaceScene.h"
#include "scene/MatchstickScene.h"
#include "scene/CandleScene.h"
#include "scene/SpiritBurnerScene.h"
#include "scene/MiniForgeScene.h"
#include "scene/SparklerScene.h"

namespace {

// ─────────────────────────────────────────────────────────────
//  应用层统一管理的全局硬件与核心资源（不由各场景重复初始化，零堆分配）
// ─────────────────────────────────────────────────────────────
static M5Canvas                            gCanvas(&M5.Display);
static flame::FlameEngine                  gEngine;
static interaction::AmbientSoundAnalyzer   gSoundAnalyzer;
static interaction::FireStateController    gFireCtrl;
static atmosphere::FireBreathingController gBreathing;
static atmosphere::FireLightingSystem      gLighting;
static audio::SoundEffectPlayer            gSfxPlayer;
static render::PixelRenderTarget           gPixelTarget;

static scene::FireplaceScene               gFireplaceScene;
static scene::MatchstickScene              gMatchstickScene;
static scene::CandleScene                  gCandleScene;
static scene::SpiritBurnerScene            gSpiritBurnerScene;
static scene::MiniForgeScene               gMiniForgeScene;
static scene::SparklerScene                gSparklerScene;
static scene::SceneManager                 gSceneManager;
static scene::SceneContext                 gSceneCtx{};

// 非阻塞帧率与音频轮询计时
static uint32_t gLastLoopUs  = 0;
static uint32_t gLastFrameUs = 0;

// ─────────────────────────────────────────────────────────────
//  IMU 50 Hz 重力感知（将真实重力映射到当前屏幕坐标系，
//  驱动火焰方向、燃烧速率、火星与烟气飘升方向）
// ─────────────────────────────────────────────────────────────
static bool     gImuReady        = false;
static float    gAccX            = 0.0f;
static float    gAccY            = 0.0f;
static float    gAccZ            = 0.0f;
static bool     gAccInitialized  = false;
static uint32_t gImuPollAccumMs  = 0u;
static float    gLastLinG        = 0.0f;
static uint32_t gShakeCooldownMs = 0u;
static bool     gPendingShake    = false;

struct HoldKey {
    bool     down       = false;
    bool     holdFired  = false;
    uint32_t pressedMs  = 0;
};

static HoldKey gBtnA{};
static HoldKey gBtnB{};

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static void syncScreenGravityFromImu() {
    if (!gImuReady || !gAccInitialized) {
        gSceneCtx.gravityX = 0.0f;
        gSceneCtx.gravityY = 1.0f;
        gSceneCtx.gravityZ = 0.0f;
        gSceneCtx.imuReady = false;
        return;
    }

    // Cardputer Adv BMI270（官方轴向图，屏幕朝向使用者、rotation 0 横屏）：
    //   X+ 指向屏幕右侧，Y+ 指向屏幕上方，Z+ 穿出屏幕。
    // 加速度计在轴朝上时读数为正。屏幕坐标系：+X 向右，+Y 向下。
    // 正向握持时 gravityX≈0, gravityY≈+1。
    float gx = 0.0f;
    float gy = 1.0f;
    const uint8_t rot = static_cast<uint8_t>(M5.Display.getRotation()) & 3u;
    switch (rot) {
        case 0u: // 横屏 240x135，键盘朝下
            gx = -gAccX;
            gy =  gAccY;
            break;
        case 1u: // 竖屏 135x240，由横屏顺时针转 90°
            gx =  gAccY;
            gy =  gAccX;
            break;
        case 2u: // 倒横屏
            gx =  gAccX;
            gy = -gAccY;
            break;
        case 3u: // 倒竖屏
            gx = -gAccY;
            gy = -gAccX;
            break;
    }

    gSceneCtx.gravityX = clampf(gx, -1.0f, 1.0f);
    gSceneCtx.gravityY = clampf(gy, -1.0f, 1.0f);
    gSceneCtx.gravityZ = clampf(gAccZ, -1.0f, 1.0f);
    gSceneCtx.imuReady = true;
}

static void updateImuGravity(uint32_t dtMs) {
    if (!gImuReady || dtMs == 0u) {
        return;
    }

    if (gShakeCooldownMs > dtMs) {
        gShakeCooldownMs -= dtMs;
    } else {
        gShakeCooldownMs = 0u;
    }

    // 约 50 Hz 轮询 IMU + 一阶低通滤波，平滑无抖动且跟手响应
    gImuPollAccumMs += dtMs;
    if (gImuPollAccumMs < 20u) {
        return;
    }
    gImuPollAccumMs = 0u;

    float ax = 0.0f, ay = 0.0f, az = 0.0f;
    if (!M5.Imu.getAccelData(&ax, &ay, &az)) {
        return;
    }

    if (!gAccInitialized) {
        gAccX = ax;
        gAccY = ay;
        gAccZ = az;
        gAccInitialized = true;
        gLastLinG       = 0.0f;
    } else {
        // 高通线性加速度分量用于检测甩动动作（必须在更新 gAcc 前计算）
        const float dx = ax - gAccX;
        const float dy = ay - gAccY;
        const float dz = az - gAccZ;
        gLastLinG = sqrtf(dx * dx + dy * dy + dz * dz);
        if (gLastLinG > 1.45f && gShakeCooldownMs == 0u) {
            gPendingShake    = true;
            gShakeCooldownMs = 550u;
        }

        gAccX = gAccX * IMU_LPF_ALPHA + ax * (1.0f - IMU_LPF_ALPHA);
        gAccY = gAccY * IMU_LPF_ALPHA + ay * (1.0f - IMU_LPF_ALPHA);
        gAccZ = gAccZ * IMU_LPF_ALPHA + az * (1.0f - IMU_LPF_ALPHA);
    }

    syncScreenGravityFromImu();
}

static void switchToMode(scene::SceneMode mode) {
    const uint8_t rot = scene::SceneManager::preferredRotationForMode(mode);
    M5.Display.setRotation(rot);
    syncScreenGravityFromImu();
    gSceneManager.selectMode(mode,
                             static_cast<uint16_t>(M5.Display.width()),
                             static_cast<uint16_t>(M5.Display.height()));
}

static bool readBtnADown() {
    const auto& keys = M5Cardputer.Keyboard.keysState();
    return keys.enter || keys.space || M5.BtnA.isPressed();
}

static bool readBtnBDown() {
    return M5Cardputer.Keyboard.keysState().tab;
}

static void updateHoldKey(HoldKey& key, bool down, uint32_t nowMs, uint32_t holdMs,
                          bool& clicked, bool& held) {
    if (down && !key.down) {
        key.down      = true;
        key.holdFired = false;
        key.pressedMs = nowMs;
    } else if (down && key.down && !key.holdFired && (nowMs - key.pressedMs) >= holdMs) {
        key.holdFired = true;
        held = true;
    } else if (!down && key.down) {
        if (!key.holdFired) {
            clicked = true;
        }
        key.down      = false;
        key.holdFired = false;
    }
}

static void handleButtons() {
    const uint32_t nowMs = millis();
    bool btnAClicked = false;
    bool btnAHeld    = false;
    bool btnBClicked = false;
    bool btnBHeld    = false;

    updateHoldKey(gBtnA, readBtnADown(), nowMs, BTN_A_HOLD_MS, btnAClicked, btnAHeld);
    updateHoldKey(gBtnB, readBtnBDown(), nowMs, BTN_B_HOLD_MS, btnBClicked, btnBHeld);

    if (btnAHeld) {
        // 长按：全局切换 普通渲染模式 <-> 精致像素渲染模式（默认普通模式）
        gSceneCtx.pixelMode = !gSceneCtx.pixelMode;
        if (gSceneCtx.sfx != nullptr) {
            gSceneCtx.sfx->play(audio::SoundEffect::CAP_CLINK, 0.65f);
        }
    } else if (btnAClicked) {
        gSceneManager.handleBtnAClick();
    }

    if (btnBHeld) {
        gSceneManager.handleBtnBHold();
    } else if (btnBClicked) {
        const scene::SceneMode nextMode = gSceneManager.nextAvailableMode();
        switchToMode(nextMode);
    }
}

} // namespace

void setup() {
    // 防止 ESP32-S3 USB CDC 在未连接串口监控器时阻塞开机
#if defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(0);
#endif
    esp_log_level_set("*", ESP_LOG_NONE);

    auto cfg = M5.config();
    cfg.serial_baudrate = 0;    // 禁止 M5Unified 自动初始化串口
    cfg.internal_spk    = true; // 开启内置扬声器能力，由 SoundEffectPlayer 与麦克风严格半双工互斥管理
    cfg.internal_mic    = true;
    cfg.internal_imu    = true;
    M5Cardputer.begin(cfg, true);
    M5.Display.setBrightness(SYSTEM_BRIGHTNESS);
    M5.Display.setRotation(scene::SceneManager::preferredRotationForMode(scene::SceneMode::FIREPLACE));

    // 初始化 IMU 用于真实重力物理感知（火焰方向、燃烧速率、烟气飘升）
    gImuReady = M5.Imu.isEnabled();
    if (!gImuReady) {
        gImuReady = M5.Imu.begin();
    }
    if (gImuReady) {
        float ax = 0.0f, ay = 0.0f, az = 0.0f;
        if (M5.Imu.getAccelData(&ax, &ay, &az)) {
            gAccX = ax; gAccY = ay; gAccZ = az;
            gAccInitialized = true;
        }
    }

    // 全局初始化麦克风分析器、燃烧状态机与半双工场景音效播放器
    gFireCtrl.init(interaction::FireControllerConfig::makeDefault());
    gSoundAnalyzer.begin(interaction::SoundAnalyzerConfig::makeDefault());
    gSfxPlayer.init(&gSoundAnalyzer);

    // M5GFX 16-bit Sprite 内部缓冲采用大端字节序（适配 SPI DMA 直接推送）
    gEngine.palette().setByteSwap(true);

    // 组装全局资源上下文并交给 SceneManager
    gSceneCtx.engine    = &gEngine;
    gSceneCtx.canvas    = &gCanvas;
    gSceneCtx.sound     = &gSoundAnalyzer;
    gSceneCtx.fireCtrl  = &gFireCtrl;
    gSceneCtx.breathing = &gBreathing;
    gSceneCtx.lighting    = &gLighting;
    gSceneCtx.sfx         = &gSfxPlayer;
    gSceneCtx.pixelTarget = &gPixelTarget;
    gSceneCtx.pixelMode   = false; // 默认普通渲染模式，长按 Enter / Space / G0 切换像素模式
    syncScreenGravityFromImu();

    gSceneManager.init(gSceneCtx,
                       &gFireplaceScene,
                       &gMatchstickScene,
                       &gCandleScene,
                       &gSpiritBurnerScene,
                       &gMiniForgeScene,
                       &gSparklerScene);

    // 默认启动进入横屏壁炉模式（Tab 切换模式；竖屏模式请顺时针旋转机身）
    switchToMode(scene::SceneMode::FIREPLACE);

    const uint32_t nowUs = micros();
    gLastLoopUs  = nowUs;
    gLastFrameUs = nowUs;
}

void loop() {
    const uint32_t nowUs = micros();
    const uint32_t loopDtMs = (nowUs - gLastLoopUs) / 1000u;
    if (loopDtMs > 0u) {
        gLastLoopUs = nowUs;
    }

    // 1. 音频采集、半双工音效状态、IMU 重力/甩动感知与按键轮询
    M5Cardputer.update();
    handleButtons();
    gSfxPlayer.update(loopDtMs);
    gSoundAnalyzer.update(loopDtMs);
    updateImuGravity(loopDtMs);

    // 2. 30 FPS 非阻塞单场景更新与渲染
    const uint32_t frameElapsedUs = nowUs - gLastFrameUs;
    constexpr uint32_t kFrameIntervalUs = 1000000u / FLAME_TARGET_FPS;
    if (frameElapsedUs < kFrameIntervalUs) {
        return;
    }

    gLastFrameUs = nowUs;
    const uint32_t dtMs = (frameElapsedUs >= 1000u) ? (frameElapsedUs / 1000u) : 1u;

    gSceneCtx.linearAccelG   = gLastLinG;
    gSceneCtx.shakeTriggered = gPendingShake;
    gPendingShake            = false;

    gSceneManager.update(dtMs);
    gSceneManager.render();

    // 屏幕始终保持纯沉浸式画面，不叠加任何文字、数字或调试信息
    gCanvas.pushSprite(0, 0);
}
