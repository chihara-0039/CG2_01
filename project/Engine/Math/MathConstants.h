#pragma once

namespace Engine {
// ラジアンの基準値。見た目の調整値と混ぜず、回転・波形・座標変換で共有する。
namespace Math {
inline constexpr float kPi = 3.14159265f;
inline constexpr float kTwoPi = 6.2831853f;
inline constexpr float kHalfPi = 1.5707963f;
inline constexpr float kQuarterPi = 0.78539816339f;
inline constexpr float kDegreesToRadians = 0.0174532925f;
inline constexpr float kRadiansToDegrees = 57.2957795f;
}

// 既存の速度・入力・モーションは60Hz基準。秒との変換を一か所に集約する。
namespace SimulationTime {
inline constexpr float kFramesPerSecond = 60.0f;
inline constexpr float kFixedDeltaSeconds = 1.0f / kFramesPerSecond;
}

} // namespace Engine
