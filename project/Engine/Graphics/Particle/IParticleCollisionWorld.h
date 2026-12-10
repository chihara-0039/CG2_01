#pragma once
#include "MyMath.h"
#include <optional>

namespace Engine {
// 粒子から必要なのは落下面の高さだけ。ゲーム固有のマップ構造は参照しない。
class IParticleCollisionWorld {
  public:
    virtual ~IParticleCollisionWorld() = default;
    virtual std::optional<float> FindImpactHeight(const Vector3 &position, float previousY) const = 0;
};

} // namespace Engine
