#pragma once
#include "MyMath.h"
#include "IslandTurnTuning.h"
#include <algorithm>
#include <cmath>
// マップの90度回転後に、描画だけを元の位置から確定位置まで補間する。
class IslandTurnMotion {
  public:
    static constexpr float kDuration = IslandTurnTuning{}.baseDuration;
    void ApplyTuning(const IslandTurnTuning &tuning) { tuning_ = tuning; }
    // 確定済みの地形を逆向き90度の表示から開始する。
    void Begin(bool reverse, int regionSize = 13) {
        elapsed_ = 0;
        duration_ = DurationForSize(regionSize, tuning_);
        direction_ = reverse ? 1.f : -1.f;
        active_ = true;
    }
    void Reset() {
        elapsed_ = duration_;
        active_ = false;
    }
    bool Active() const { return active_; }
    float TotalDuration() const { return duration_; }
    float Progress() const { return std::clamp(elapsed_ / duration_, 0.f, 1.f); }
    // 大きな街区は重量感を出す。既存の13マス以下の橋は従来の時間を保つ。
    static float DurationForSize(int size, const IslandTurnTuning &tuning = {}) {
        return tuning.baseDuration + std::clamp((size - tuning.sizeThreshold) * tuning.extraPerCell, 0.f, tuning.maxExtra);
    }
    // 非アクティブ期間や異常な時間値を持ち越さず、最後は必ず確定角度へ止める。
    void Advance(float delta) {
        if (!active_ || !std::isfinite(delta) || delta <= 0) {
            return;
        }
        elapsed_ = (std::min)(duration_, elapsed_ + delta);
        active_ = elapsed_ < duration_;
    }
    float Angle() const {
        const float t = Progress();
        return direction_ * 1.57079632679f * (1 - t * t * (3 - 2 * t));
    }
    // XZ平面の回転とモデルの向きを同じ進捗で変える。Yの高さは保つ。
    Engine::Transform Sample(const Engine::Transform &target, const Engine::Vector3 &pivot) const {
        auto pose = target;
        const float a = Angle(), x = target.translate.x - pivot.x, z = target.translate.z - pivot.z;
        pose.translate.x = pivot.x + x * std::cos(a) - z * std::sin(a);
        pose.translate.z = pivot.z + x * std::sin(a) + z * std::cos(a);
        pose.rotate.y -= a;
        return pose;
    }

  private:
    IslandTurnTuning tuning_;
    float elapsed_ = kDuration, direction_ = 1;
    float duration_ = kDuration;
    bool active_ = false;
};
