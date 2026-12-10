#pragma once
#include "MathConstants.h"
#include <algorithm>
#include <cmath>

namespace StarGet {
// 受け取り・跳躍・文字表示の演出時刻とサイズ。
inline constexpr float kHopStart = .2f;
inline constexpr float kHopSeconds = .65f;
inline constexpr float kHopHeight = .3f;
inline constexpr float kLiftSeconds = .75f;
inline constexpr float kSpinSeconds = .9f;
inline constexpr float kScaleBase = .25f;
inline constexpr float kScaleGrowth = .85f;
inline constexpr float kScaleSeconds = .7f;
inline constexpr float kScalePulse = .09f;
inline constexpr float kScalePulseFrequency = 14.f;
inline constexpr float kScalePulseDamping = 3.f;
inline constexpr float kCaptionStart = .65f;
inline constexpr float kCaptionFadeSeconds = .3f;
constexpr float kDuration = 3.6f;
inline float Ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}
struct Frame {
    float lift, hop, spin, scale, cameraBlend, poseTime, caption;
};
// 星の受け取り・跳躍・決めポーズを同じ時刻から再現する。
inline Frame Evaluate(float time) {
    const float t = (std::max)(time, 0.0f);
    const float jump = std::clamp((t - kHopStart) / kHopSeconds, 0.0f, 1.0f);
    return {Ease(t / kLiftSeconds),
            kHopHeight * std::sin(jump * Engine::Math::kPi),
            (1 - Ease(t / kSpinSeconds)) * Engine::Math::kTwoPi,
            kScaleBase + kScaleGrowth * Ease(t / kScaleSeconds) +
                kScalePulse * std::sin(t * kScalePulseFrequency) * std::exp(-t * kScalePulseDamping),
            Ease(t / kLiftSeconds),
            (std::min)(t, 1.0f),
            Ease((t - kCaptionStart) / kCaptionFadeSeconds)};
}
}
