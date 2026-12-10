#pragma once
#include "Particle.h"
#include <array>
#include <optional>

namespace Engine {
namespace ParticleRendering {
enum class Batch { Plane, AlphaPlane, Ring, Cylinder };
// Particle::Type順。ブレンド方式と形状の選択を描画バッファの登録へ結び付ける。
struct Definition {
    Batch batch = Batch::Plane;
    std::optional<float> alphaShape;
};
inline constexpr std::array<Definition, 13> kCatalog{{{},
                                                      {},
                                                      {Batch::Ring},
                                                      {Batch::Cylinder},
                                                      {},
                                                      {},
                                                      {},
                                                      {Batch::AlphaPlane},
                                                      {Batch::Plane, 0.f},
                                                      {Batch::AlphaPlane},
                                                      {},
                                                      {},
                                                      {Batch::AlphaPlane}}};
inline constexpr Definition kDefault{};

// 平面のアクセントだけを通常合成へ送り、不正な種類は従来の平面描画へ戻す。
constexpr Batch Get(Particle::Type type, float shape) {
    const auto index = static_cast<size_t>(type);
    const auto &definition = index < kCatalog.size() ? kCatalog[index] : kDefault;
    return definition.alphaShape && shape == *definition.alphaShape ? Batch::AlphaPlane : definition.batch;
}
} // namespace ParticleRendering

} // namespace Engine
