#pragma once
#include "MyMath.h"

// ステージ俯瞰→開始位置への着地。描画APIから分け、経路の終端を検証できるようにする。
namespace StageFlyover {
constexpr float kOrbitDuration = 4.8f;
constexpr float kLandingDuration = 1.2f;
constexpr float kDuration = kOrbitDuration + kLandingDuration;
struct Pose {
    Engine::Vector3 position;
    Engine::Vector3 rotation;
    float fov;
};
Pose Evaluate(float seconds, const Engine::Vector3 &center, float radius, const Pose &destination);
}

// 到着演出は物理移動と分離し、着地時にスポーン位置へ正確に戻す。
namespace StageArrival {
constexpr float kCloudExitTime = .55f;
constexpr float kOrbitDuration = 3.8f;
constexpr float kLandingDuration = 1.6f;
constexpr float kFlightDuration = kOrbitDuration + kLandingDuration;
constexpr float kFadeDuration = .45f;
struct Frame {
    StageFlyover::Pose camera;
    Engine::Vector3 playerPosition;
    Engine::Vector3 playerRotation;
    float cloudAlpha;
    float letterbox;
    bool landed;
    bool finished;
    bool playerVisible;
};
Frame Evaluate(float seconds, const Engine::Vector3 &center, float radius, const Engine::Vector3 &spawn,
               const StageFlyover::Pose &destination, const Engine::Vector3 &spawnRotation = {});
}
