#pragma once
#include "Particle.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace Engine {
// 更新後の粒子を借用する作業領域。確保した容量は次フレームにも使う。
class ParticleDrawOrder {
  public:
    struct Entry {
        const Particle *particle;
        float depth;
        uint32_t sequence;
    };

    // 奥行きは粒子ごとに一度だけ計算。同じ奥行きは入力順を保つ。
    template <class Range> void Build(const Range &particles, const Matrix4x4 &view) {
        entries_.clear();
        entries_.reserve(particles.size());
        for (const Particle &particle : particles) {
            if (particle.lifeTime < 0) {
                continue;
            }
            const Vector3 &position = particle.transform.translate;
            const float depth =
                position.x * view.m[0][2] + position.y * view.m[1][2] + position.z * view.m[2][2] + view.m[3][2];
            entries_.push_back({&particle, std::isfinite(depth) ? depth : -std::numeric_limits<float>::infinity(),
                                static_cast<uint32_t>(entries_.size())});
        }
        std::sort(entries_.begin(), entries_.end(), [](const Entry &a, const Entry &b) {
            return a.depth == b.depth ? a.sequence < b.sequence : a.depth > b.depth;
        });
    }

    const std::vector<Entry> &Entries() const { return entries_; }

  private:
    std::vector<Entry> entries_;
};

} // namespace Engine
