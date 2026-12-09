#pragma once
// 外部ファイルがない場合も、従来と同じ動作を保つ初期値。
struct IslandTurnTuning {
    float baseDuration = 0.65f; // 小さな島の回転時間（秒）
    float sizeThreshold = 13.0f; // 延長し始める島の幅（マス）
    float extraPerCell = 0.045f; // 1マスごとの延長（秒/マス）
    float maxExtra = 1.15f; // 延長の上限（秒）
};
