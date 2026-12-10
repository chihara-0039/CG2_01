#pragma once
#include "MathConstants.h"
#include <array>
#include <cstddef>

namespace Engine {
namespace LightningDirections {
inline constexpr float Pi = Math::kPi;
struct Definition {
    bool radial;
    size_t source; // 0は斬撃方向、1は指定方向。
    float alternatingAngle;
};
inline constexpr std::array<Definition, 4> Catalog{{
    {true, 0, 0},
    {false, 0, 0},
    {false, 0, Pi},
    {false, 1, 0},
}};

// 不正なモードも、旧実装と同じ放射状の設定へ戻す。
constexpr const Definition &Get(int mode) {
    return mode >= 0 && static_cast<size_t>(mode) < Catalog.size() ? Catalog[mode] : Catalog.front();
}

// 向きの基準と交互角度を同じ式で適用する。乱数は呼出元の放射モードだけで使う。
constexpr float DirectedAngle(const Definition &definition, float slash, float custom, int index) {
    const std::array<float, 2> sources{{slash + Pi * .5f, custom}};
    return sources[definition.source] + (index % 2) * definition.alternatingAngle;
}
} // namespace LightningDirections

} // namespace Engine
