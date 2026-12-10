#pragma once

namespace Engine {
// 接触した材質を描画側へ渡す。天候やステージ型への依存は持たない。
enum class ContactSurface { Dirt, Stone, Snow, Ice, Wet };

} // namespace Engine
