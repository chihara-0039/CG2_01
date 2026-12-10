#include "StageFlyover.h"
#include "MathConstants.h"
#include <algorithm>
#include <cmath>

namespace {
float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return std::clamp(t * t * t * (t * (t * 6 - 15) + 10), 0.0f, 1.0f); // 開始・終了の速度と加速度を0にする
}
float Mix(float a, float b, float t) {
    return a + (b - a) * t;
}
float MixAngle(float a, float b, float t) {
    return a + std::remainder(b - a, Engine::Math::kTwoPi) * t;
}
}

// ステージ全景を巡るカメラの位置と角度を、経過時間から計算する。
StageFlyover::Pose StageFlyover::Evaluate(float seconds, const Engine::Vector3 &center, float radius,
                                          const Pose &destination) {
    if (seconds >= kDuration) {
        return destination;
    }
    seconds = (std::max)(seconds, 0.0f);
    radius = (std::max)(radius, 3.0f);
    // ステージ中心の周りを必ず360度回ってから着地へ進む。
    const float sweep = Smooth(seconds / kOrbitDuration);
    const float yaw = destination.rotation.y - .60f + Engine::Math::kTwoPi * sweep;
    constexpr float kPitch = .65f;
    // 大ステージを球ごと収めようとして引き続けず、画角を広げて距離を抑える。
    const float tourFov = .90f + .15f * std::clamp((radius - 18.0f) / 12.0f, 0.0f, 1.0f);
    const float framedRadius = (std::min)(radius, 22.0f);
    const float distance = (std::min)(framedRadius / std::sin(tourFov * .5f) * 1.10f, 50.0f);
    const Engine::Vector3 orbit = {center.x - std::sin(yaw) * std::cos(kPitch) * distance,
                                   center.y + std::sin(kPitch) * distance,
                                   center.z - std::cos(yaw) * std::cos(kPitch) * distance};
    // 周回の途中でスポーンへ寄せない。一周完了後の別フェーズで移動する。
    const float landing = Smooth((seconds - kOrbitDuration) / kLandingDuration);
    return {{Mix(orbit.x, destination.position.x, landing), Mix(orbit.y, destination.position.y, landing),
             Mix(orbit.z, destination.position.z, landing)},
            {MixAngle(kPitch, destination.rotation.x, landing), MixAngle(yaw, destination.rotation.y, landing),
             MixAngle(0, destination.rotation.z, landing)},
            Mix(tourFov, destination.fov, landing)};
}

// 飛行から着地までのプレイヤー・カメラ・雲の見え方を、経過時間から計算する。
StageArrival::Frame StageArrival::Evaluate(float seconds, const Engine::Vector3 &center, float radius,
                                           const Engine::Vector3 &spawn, const StageFlyover::Pose &destination,
                                           const Engine::Vector3 &spawnRotation) {
    seconds = (std::max)(seconds, 0.0f);
    const float t = std::clamp(seconds / kFlightDuration, 0.0f, 1.0f);
    // 主人公そのものが舞台中心を一周する。周回を終えてから開始地点へ降りる。
    constexpr float kTwoPi = Engine::Math::kTwoPi;
    const float orbitTime = std::clamp(seconds / kOrbitDuration, 0.0f, 1.0f);
    const float orbitProgress = orbitTime * orbitTime * (2 - orbitTime);
    const float landing = Smooth((seconds - kOrbitDuration) / kLandingDuration);
    const float dx = spawn.x - center.x, dz = spawn.z - center.z;
    const float spawnRadius = std::sqrt(dx * dx + dz * dz);
    const float startAngle = spawnRadius > .1f ? std::atan2(dx, dz) : destination.rotation.y + Engine::Math::kPi;
    const float angle = startAngle + kTwoPi * orbitProgress;
    const float baseRadius = (std::max)(spawnRadius + 5, std::clamp(radius, 10.0f, 36.0f));
    const float ringRadius = baseRadius * (1 + .10f * std::sin(orbitProgress * Engine::Math::kPi));
    const float cruiseHeight = (std::max)(spawn.y + 10, center.y + (std::min)(radius, 32.0f) + 4);
    const float height = cruiseHeight + 4 * (1 - orbitProgress);
    const Engine::Vector3 orbit{center.x + std::sin(angle) * ringRadius, height,
                                center.z + std::cos(angle) * ringRadius};
    Engine::Vector3 player = orbit;
    if (seconds >= kOrbitDuration) {
        // Carry the orbit's velocity into a curved descent. Do not ease to a stop
        // at either the orbit seam or just above the ground.
        const float q = std::clamp((seconds - kOrbitDuration) / kLandingDuration, 0.0f, 1.0f);
        const float q2 = q * q, q3 = q2 * q;
        const float h00 = 2 * q3 - 3 * q2 + 1, h10 = q3 - 2 * q2 + q, h01 = -2 * q3 + 3 * q2, h11 = q3 - q2;
        const Engine::Vector3 entry{center.x + std::sin(startAngle) * baseRadius, cruiseHeight,
                                    center.z + std::cos(startAngle) * baseRadius};
        const float radial = -baseRadius * .1f * Engine::Math::kPi / kOrbitDuration;
        const float angular = kTwoPi / kOrbitDuration;
        const Engine::Vector3 velocity{std::cos(startAngle) * baseRadius * angular + std::sin(startAngle) * radial,
                                       -4 / kOrbitDuration,
                                       -std::sin(startAngle) * baseRadius * angular + std::cos(startAngle) * radial};
        auto descend = [&](float from, float speed, float to, float impact) {
            return h00 * from + h10 * speed * kLandingDuration + h01 * to + h11 * impact * kLandingDuration;
        };
        player = {descend(entry.x, velocity.x, spawn.x, 0), descend(entry.y, velocity.y, spawn.y, -8),
                  descend(entry.z, velocity.z, spawn.z, 0)};
    }
    if (t >= 1) {
        player = spawn;
    }
    const float yaw = angle + 1.57079632679f;
    // A distant stage tour: frame both the stage and the actual player rather
    // than inheriting the outgoing stage-select camera's off-centre view.
    const Engine::Vector3 torso{player.x, player.y + .8f, player.z};
    const Engine::Vector3 endForward{std::sin(destination.rotation.y) * std::cos(destination.rotation.x),
                                     -std::sin(destination.rotation.x),
                                     std::cos(destination.rotation.y) * std::cos(destination.rotation.x)};
    const Engine::Vector3 endRelative{destination.position.x - spawn.x, destination.position.y - (spawn.y + .8f),
                                      destination.position.z - spawn.z};
    const float endDistance =
        std::sqrt(endRelative.x * endRelative.x + endRelative.y * endRelative.y + endRelative.z * endRelative.z);
    const Engine::Vector3 endTarget{destination.position.x + endForward.x * endDistance,
                                    destination.position.y + endForward.y * endDistance,
                                    destination.position.z + endForward.z * endDistance};
    const Engine::Vector3 joint{Mix(center.x, torso.x, .55f), Mix(center.y, torso.y, .55f),
                                Mix(center.z, torso.z, .55f)};
    const Engine::Vector3 target{Mix(joint.x, endTarget.x, landing), Mix(joint.y, endTarget.y, landing),
                                 Mix(joint.z, endTarget.z, landing)};
    const float span =
        std::sqrt((torso.x - center.x) * (torso.x - center.x) + (torso.y - center.y) * (torso.y - center.y) +
                  (torso.z - center.z) * (torso.z - center.z));
    constexpr float kTourFov = 1.0f;
    const float tourDistance = (radius * .7f + span * .6f + 3) / std::sin(kTourFov * .5f);
    const float cameraYaw = MixAngle(angle + .65f, std::atan2(-endForward.x, -endForward.z), landing);
    const float elevation = Mix(.5f, std::asin(std::clamp(-endForward.y, -1.0f, 1.0f)), landing);
    const float fov = Mix(kTourFov, destination.fov, landing);
    const Engine::Vector3 unit{std::sin(cameraYaw) * std::cos(elevation), std::sin(elevation),
                               std::cos(cameraYaw) * std::cos(elevation)};
    const Engine::Vector3 a{torso.x - target.x, torso.y - target.y, torso.z - target.z};
    const float aimYaw = cameraYaw + Engine::Math::kPi;
    const float side = a.x * std::cos(aimYaw) - a.z * std::sin(aimYaw);
    const float up = a.x * std::sin(aimYaw) * std::sin(elevation) + a.y * std::cos(elevation) +
                     a.z * std::cos(aimYaw) * std::sin(elevation);
    const float axial = a.x * unit.x + a.y * unit.y + a.z * unit.z;
    const float safeDepth =
        (std::max)({(std::abs(side) + 1.0f) / (std::tan(fov * .5f) * (1280.0f / 720) * .55f),
                    (std::abs(up) + 1.0f) / (std::tan(fov * .5f) * .55f), (std::min)(12.0f, endDistance)});
    const float distance = (std::max)(Mix(tourDistance, endDistance, landing), axial + safeDepth);
    const Engine::Vector3 position{target.x + std::sin(cameraYaw) * std::cos(elevation) * distance,
                                   target.y + std::sin(elevation) * distance,
                                   target.z + std::cos(cameraYaw) * std::cos(elevation) * distance};
    const Engine::Vector3 direction{target.x - position.x, target.y - position.y, target.z - position.z};
    StageFlyover::Pose camera{
        position,
        {-std::atan2(direction.y, std::sqrt(direction.x * direction.x + direction.z * direction.z)),
         std::atan2(direction.x, direction.z), MixAngle(0, destination.rotation.z, landing)},
        fov};
    if (t >= 1) {
        camera = destination;
    }
    const float fade = Smooth((seconds - kFlightDuration) / kFadeDuration);
    // モデルの正面は-Z。進入方向へ向け、胴体を寝かせて飛行姿勢にする。
    // 終盤でバンクも解き、入力解禁前に元の立ち姿へ正確に戻す。
    const float upright = landing;
    const Engine::Vector3 flightRotation{-.95f, yaw + Engine::Math::kPi,
                                         -.48f * std::sin(orbitProgress * Engine::Math::kPi)};
    const Engine::Vector3 playerRotation = t >= 1
                                               ? spawnRotation
                                               : Engine::Vector3{Mix(flightRotation.x, spawnRotation.x, upright),
                                                                 MixAngle(flightRotation.y, spawnRotation.y, upright),
                                                                 Mix(flightRotation.z, spawnRotation.z, upright)};
    return {camera,
            player,
            playerRotation,
            1 - Smooth(seconds / 1.25f),
            1 - fade,
            seconds >= kFlightDuration,
            seconds >= kFlightDuration + kFadeDuration,
            seconds >= kCloudExitTime};
}
