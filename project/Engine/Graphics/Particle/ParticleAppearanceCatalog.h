#pragma once
#include "ContactSurface.h"
#include "MyMath.h"
#include "Particle.h"
#include <array>
#include <optional>

namespace Engine {
namespace ParticleAppearance {
struct ColorPair {
    Vector4 primary;
    Vector4 secondary;
};
inline constexpr std::array<ColorPair, 4> kFireworks{{
    {{1, .34f, .12f, 1}, {1, .88f, .24f, 1}},
    {{.22f, .72f, 1, 1}, {.72f, .94f, 1, 1}},
    {{1, .20f, .68f, 1}, {.72f, .30f, 1, 1}},
    {{.34f, 1, .40f, 1}, {1, .92f, .36f, 1}},
}};
struct Chip {
    Particle::Type type;
    float shape, size, sizeSpread, stretch, life, lifeSpread;
    Vector4 color;
    int interval;
};
inline constexpr Chip kSnowChip{
    Particle::Type::Debris, ParticleShape::kStone, .035f, .035f, .8f, .25f, .18f, {.94f, .98f, 1, .8f}, 3};
inline constexpr Chip kIceChip{
    Particle::Type::Debris, ParticleShape::kStone, .035f, .035f, .8f, .25f, .18f, {.65f, .88f, 1, .7f}, 1};
inline constexpr Chip kWaterDrop{
    Particle::Type::Accent, ParticleShape::kCircle, .025f, .02f, 2.5f, .22f, .13f, {.48f, .76f, .86f, .55f}, 1};
struct Dust {
    Vector4 color;
    float lift;
    std::optional<Chip> chip;
};
// Dirt / Stone / Snow / Ice / Wet。雪の浮きやすさも表の値として適用する。
inline constexpr std::array<Dust, 5> kSurfaces{{
    {{.62f, .48f, .30f, .48f}, 1},
    {{.61f, .62f, .58f, .34f}, 1},
    {{.90f, .96f, 1, .58f}, 1.4f, kSnowChip},
    {{.62f, .48f, .30f, .48f}, 1, kIceChip},
    {{.62f, .48f, .30f, .48f}, 1, kWaterDrop},
}};

// 想定外の接触材質にも通常の土埃を返し、表の範囲外を参照しない。
constexpr const Dust &ForSurface(ContactSurface surface) {
    const auto index = static_cast<size_t>(surface);
    return index < kSurfaces.size() ? kSurfaces[index] : kSurfaces.front();
}
// 値だけを差し替えられる実行時スナップショット。材質の順番や描画形式は変更しない。
struct Settings {
    std::array<ColorPair, kFireworks.size()> fireworks = kFireworks;
    std::array<Dust, kSurfaces.size()> surfaces = kSurfaces;
    const Dust &ForSurface(ContactSurface surface) const {
        const auto index = static_cast<size_t>(surface);
        return index < surfaces.size() ? surfaces[index] : surfaces.front();
    }
};
} // namespace ParticleAppearance

} // namespace Engine
