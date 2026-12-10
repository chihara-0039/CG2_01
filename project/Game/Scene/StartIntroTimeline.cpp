#include "StartIntroTimeline.h"
#include <algorithm>

// 到着演出の時刻から、段階・表示量・入力制限を計算する。
StartIntroTimeline::Frame StartIntroTimeline::Evaluate(float seconds) {
    seconds = (std::max)(seconds, 0.0f);
    // 表示・効果音・操作解禁が、すべて同じ1秒の拍を参照する。
    constexpr float kStarts[] = {0, kCountInterval, 2 * kCountInterval, kGoTime};
    const int cue = seconds < kStarts[1] ? 0 : seconds < kStarts[2] ? 1 : seconds < kStarts[3] ? 2 : 3;
    const float local = seconds - kStarts[cue];
    constexpr float kPopSettleSeconds = .22f;
    constexpr float kPopScale = .32f;
    constexpr float kGoExitScale = .18f;
    const float settle = std::clamp(local / kPopSettleSeconds, 0.0f, 1.0f);
    const float pop = (1.0f - settle) * (1.0f - settle);
    const float blend = std::clamp(seconds / kGoTime, 0.0f, 1.0f);
    const float exit = std::clamp((seconds - kGoTime) / (kDuration - kGoTime), 0.0f, 1.0f);
    return {cue,
            1.0f + kPopScale * pop + (cue == 3 ? kGoExitScale * exit : 0.0f),
            1.0f - exit,
            blend * blend * (3.0f - 2.0f * blend),
            1.0f - exit,
            seconds < kGoTime,
            seconds >= kDuration};
}
