#pragma once
#include <Arduino.h>

// ─────────────────────────────────────────────────────────────
//  M5Stack Cardputer Adv Hardware Template Config
//  面板与 StickS3 同为 1.14" 135x240；Cardputer Adv 的 rotation 0
//  已是横屏 240x135，竖屏模式改用 rotation 1。
// ─────────────────────────────────────────────────────────────

static constexpr int    SCREEN_W_P         = 135;
static constexpr int    SCREEN_H_P         = 240;

static constexpr int    SCREEN_W_L         = 240;
static constexpr int    SCREEN_H_L         = 135;

// FlameEngine 首轮默认模拟分辨率（与屏幕尺寸呈 3x3 比例）
static constexpr uint16_t FLAME_SIM_W_L    = 80;
static constexpr uint16_t FLAME_SIM_H_L    = 45;
static constexpr uint16_t FLAME_SIM_W_P    = 45;
static constexpr uint16_t FLAME_SIM_H_P    = 80;

static constexpr uint32_t FLAME_TARGET_FPS = 30;

static constexpr float  IMU_LPF_ALPHA      = 0.52f;
static constexpr float  IMU_DEADZONE       = 0.12f;

static constexpr uint8_t SYSTEM_VOLUME     = 120;
static constexpr uint8_t SYSTEM_BRIGHTNESS = 80;

// Cardputer Adv 没有外接震动马达脚；保留常量以免旧配置引用失效。
static constexpr int    VIBR_PIN           = -1;
static constexpr int    VIBR_PWM_CHANNEL   = 2;
static constexpr int    VIBR_PWM_FREQ      = 10000;
static constexpr int    VIBR_PWM_BITS      = 8;

// 按键映射：Enter / Space / G0 = 原 BtnA；Tab = 原 BtnB
static constexpr uint32_t BTN_A_HOLD_MS    = 600;
static constexpr uint32_t BTN_B_HOLD_MS    = 800;

// 全局像素渲染放大倍率配置（运行时长按 Enter / Space / G0 在普通模式 <-> 像素模式间全局切换）：
//   2 = 2x 整数最近邻放大（横屏 120x68 / 竖屏 68x120，精致像素风）
//   3 = 3x 整数最近邻放大（横屏 80x45  / 竖屏 45x80 ，经典复古大像素）
#ifndef PIXEL_RENDER_SCALE
#define PIXEL_RENDER_SCALE 2
#endif
