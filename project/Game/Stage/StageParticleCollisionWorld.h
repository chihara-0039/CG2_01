#pragma once
#include "StageMap.h"
#include "../../Engine/Graphics/Particle/IParticleCollisionWorld.h"
#include <algorithm>
#include <cmath>

// マップは所有しない。同期的な粒子更新の間だけ地形の問い合わせを仲介する。
class StageParticleCollisionWorld final : public Engine::IParticleCollisionWorld {
  public:
    explicit StageParticleCollisionWorld(const StageMap &stage) : stage_(stage) {}

    // 落下前後のセルを上から調べる。マップ外の空間は走査せず、すり抜けを防ぐ。
    std::optional<float> FindImpactHeight(const Engine::Vector3 &position, float previousY) const override {
        if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) ||
            !std::isfinite(previousY) || position.x < -0.5f || position.x >= stage_.GetWidth() - 0.5f ||
            position.z < -0.5f || position.z >= stage_.GetDepth() - 0.5f) {
            return std::nullopt;
        }
        const int x = static_cast<int>(std::floor(position.x + 0.5f));
        const int z = static_cast<int>(std::floor(position.z + 0.5f));
        if (x < 0 || x >= stage_.GetWidth() || z < 0 || z >= stage_.GetDepth()) {
            return std::nullopt;
        }
        const int top = static_cast<int>(
            std::clamp(std::floor(previousY + 0.5f), -1.0f, static_cast<float>(stage_.GetHeight() - 1)));
        const int bottom =
            static_cast<int>(std::clamp(std::floor(position.y + 0.5f), 0.0f, static_cast<float>(stage_.GetHeight())));
        for (int y = top; y >= bottom; --y) {
            const MapCell *cell = stage_.GetCell(x, y, z);
            if (cell && cell->type != BlockType::None) {
                return static_cast<float>(y) + 0.6f;
            }
        }
        return std::nullopt;
    }

  private:
    const StageMap &stage_;
};
