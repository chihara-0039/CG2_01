#pragma once

namespace Engine {
// 粒子更新の軌道・拡縮・回転。発生レシピとは独立して調整する。
struct ParticleMotionTuning {
    float accentGravity = .25f;          // 演出粒の落下係数（m/s^2）
    float accentBaseScale = .65f;        // 演出粒の基本拡縮（倍率）
    float accentPulseScale = .5f;        // 演出粒の膨らみ（倍率）
    float accentShrink = .65f;           // 演出粒の縮小率（倍率）
    float accentSpin = .7f;              // 演出粒の回転速度（rad/s）
    float dustDrag = 4.f;                // 土煙の速度減衰（1/s）
    float dustRise = .12f;               // 土煙の浮上速度（m/s）
    float dustBaseScale = .65f;          // 土煙の初期拡縮（倍率）
    float dustScaleGrowth = 1.65f;       // 土煙の拡大幅（倍率）
    float dustSpin = .35f;               // 土煙の回転速度（rad/s）
    float adventureGravity = .35f;       // 回収・配置粒の落下係数（m/s^2）
    float adventureBaseScale = .65f;     // 回収・配置粒の基本拡縮（倍率）
    float adventurePulseScale = .8f;     // 回収・配置粒の膨らみ（倍率）
    float inwardRingScale = 1.2f;        // 吸込リングの開始倍率（倍率）
    float outwardRingScale = .2f;        // 展開リングの開始倍率（倍率）
    float outwardRingGrowth = 1.6f;      // 展開リングの拡大幅（倍率）
    float bubbleRingScale = .6f;         // 泡リングの開始倍率（倍率）
    float bubbleRingGrowth = 1.8f;       // 泡リングの拡大幅（倍率）
    float adventureShrink = .85f;        // 回収粒の消滅時縮小率（倍率）
    float pillarRiseFraction = .35f;     // 光柱の立上がり時間割合（0-1）
    float pillarBaseHeight = .05f;       // 光柱の初期高さ倍率（倍率）
    float adventureSpin = 1.3f;          // 回収・配置粒の回転速度（rad/s）
    float debrisGravity = 4.9f;          // 石片の落下係数（m/s^2）
    float debrisSpinSpread = 4.5f;       // 石片の回転ばらつき（rad/s）
    float debrisBaseSpin = 2.f;          // 石片の基本回転速度（rad/s）
    float debrisMinimumScale = .7f;      // 石片の終端拡縮（倍率）
    float debrisRemainingScale = .3f;    // 石片の寿命に応じた拡縮（倍率）
    float fireworkGravity = .0012f;      // 花火の落下加速（m/frame^2）
    float fireworkMinimumSize = .035f;   // 花火の終端サイズ（m）
    float fireworkRemainingSize = .075f; // 花火の寿命に応じたサイズ（m）
};
inline constexpr ParticleMotionTuning kDefaultParticleMotionTuning{};

} // namespace Engine
