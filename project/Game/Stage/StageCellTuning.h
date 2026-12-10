#pragma once

// 敵と足場の進行速度・時間。既存ステージの初期挙動を保つ。
struct StageCellTuning {
    float timedAppearDelay = 1.2f;      // 時間差ブロックの出現間隔（秒）
    float timedActiveSeconds = 3.f;     // 時間差ブロックの表示時間（秒）
    float timedRestSeconds = 1.5f;      // 時間差ブロックの休止時間（秒）
    float crumbleSeconds = 1.f;         // 足場が崩れるまでの時間（秒）
    float respawnSeconds = 3.f;         // 崩れた足場の復活時間（秒）
    float movingFloorSpeed = 1.f;       // 動く足場の往復速度（rad/s）
    float walkerSpeed = 2.f;            // 歩く敵の往復速度（rad/s）
    float walkerRange = 2.f;            // 歩く敵の移動幅（m）
    float flyerSpeed = 1.5f;            // 飛ぶ敵の往復速度（rad/s）
    float flyerRange = 2.5f;            // 飛ぶ敵の移動幅（m）
    float chaserRange = 8.f;            // 追尾する敵の活動範囲（m）
    float chaserSpeed = 1.2f;           // 追尾する敵の速度（m/s）
    float chaserReturnSpeed = 1.f;      // 追尾する敵の帰還速度（m/s）
    float chaserArrivalDistance = .05f; // 追尾する敵の到着許容距離（m）
};
inline constexpr StageCellTuning kDefaultStageCellTuning{};
