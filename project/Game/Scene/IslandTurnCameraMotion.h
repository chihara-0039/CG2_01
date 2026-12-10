#pragma once
#include "MathConstants.h"
#include "MyMath.h"
#include <algorithm>
#include <cmath>

// 大きな島の回転中だけ全景へ引き、終了時には操作前の視点へ戻す。
class IslandTurnCameraMotion {
  public:
    struct Pose {
        Engine::Vector3 position;
        Engine::Vector3 rotation;
        float fov;
    };
    // プレイ時の向きを保ったまま、島の中心を見渡す撮影位置を求める。
    void Begin(const Pose &source, const Engine::Vector3 &focus, int regionSize) {
        source_ = source;
        active_ = regionSize >= 21;
        float x = source.position.x - focus.x, z = source.position.z - focus.z;
        const float length = std::hypot(x, z);
        if (length < .01f) {
            x = 0;
            z = -1;
        } else {
            x /= length;
            z /= length;
        }
        overview_.position = {focus.x + x * regionSize * 1.7f, focus.y + regionSize * 1.2f,
                              focus.z + z * regionSize * 1.7f};
        overview_.rotation = {std::atan2(overview_.position.y - focus.y, regionSize * 1.7f),
                              std::atan2(focus.x - overview_.position.x, focus.z - overview_.position.z), 0};
        overview_.fov = .95f;
    }
    bool Active() const { return active_; }
    void Reset() { active_ = false; }
    // 始動で引き、中盤は全景を保ち、停止までに元のカメラへ戻す。
    Pose Sample(float progress) const {
        if (!active_ || progress <= 0 || progress >= 1) {
            return source_;
        }
        float weight = std::clamp((std::min)(progress, 1 - progress) / .25f, 0.f, 1.f);
        weight = weight * weight * (3 - 2 * weight);
        const auto lerp = [weight](float from, float to) { return from + (to - from) * weight; };
        const float yaw = source_.rotation.y +
                          std::remainder(overview_.rotation.y - source_.rotation.y, Engine::Math::kTwoPi) * weight;
        return {{lerp(source_.position.x, overview_.position.x), lerp(source_.position.y, overview_.position.y),
                 lerp(source_.position.z, overview_.position.z)},
                {lerp(source_.rotation.x, overview_.rotation.x), yaw, lerp(source_.rotation.z, 0)},
                lerp(source_.fov, overview_.fov)};
    }

  private:
    Pose source_{}, overview_{};
    bool active_ = false;
};
