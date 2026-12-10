#pragma once

// ステージファイル・当たり判定・編集ツールで一致させる、セルと複合パーツの構造仕様。
namespace StageGrid {
inline constexpr float kCellSize = 1.0f;
inline constexpr float kHalfCell = kCellSize * 0.5f;
inline constexpr int kCustomPartSize = 3;
inline constexpr int kCustomPartLastIndex = kCustomPartSize - 1;
inline constexpr int kCustomPartCount = 5;
inline constexpr int kQuarterTurnsPerRevolution = 4;
}

// 保存形式のビット配置と桁割り。調整項目ではなく、旧ステージとの互換性を保つ仕様。
namespace StageEncoding {
inline constexpr int kBubbleContentsMask = 0xFFFF;
inline constexpr int kBubbleCustomIdShift = 16;
inline constexpr int kMovingFloorMask = 0xFF;
inline constexpr int kMovingFloorYShift = 8;
inline constexpr int kMovingFloorZShift = 16;
inline constexpr int kMovingFloorBias = 10;
inline constexpr int kMovingFloorMaximumTravel = 10;
inline constexpr int kDefaultMovingFloorTravel = 3;
inline constexpr int kTimedOrderRadix = 10;
inline constexpr int kTimedGroupCount = 10;
}
