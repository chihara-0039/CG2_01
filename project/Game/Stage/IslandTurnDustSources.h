#pragma once
#include "StageMap.h"
#include <algorithm>
#include <vector>
#include <cmath>
namespace IslandTurnDustSources {
inline constexpr size_t kMaxEdgeSources = 16;
inline constexpr size_t kMaxSurfaceSources = 48;

// 候補全体から等間隔に採用し、偏りと発生数の増加を抑える。
inline std::vector<Engine::Vector3> SampleEvenly(const std::vector<Engine::Vector3> &candidates, size_t maximum) {
    const size_t count = (std::min)(maximum, candidates.size());
    std::vector<Engine::Vector3> sources;
    sources.reserve(count);
    for (size_t index = 0; index < count; ++index) {
        sources.push_back(candidates[index * candidates.size() / count]);
    }
    return sources;
}

// 実在する石の外縁だけから発生させる。空の島や長い回廊でも発生点は16個まで。
inline std::vector<Engine::Vector3> FindEdges(const StageMap &map, const RotationRegion &region) {
    std::vector<int> bottom(region.size * region.size, -1);
    for (int z = 0; z < region.size; ++z) {
        for (int x = 0; x < region.size; ++x) {
            for (int y = 0; y < map.GetHeight(); ++y) {
                const auto *cell = map.GetCell(region.x + x, y, region.z + z);
                if (cell && cell->isSolid) {
                    bottom[z * region.size + x] = y;
                    break;
                }
            }
        }
    }
    const auto filled = [&](int x, int z) {
        return x >= 0 && z >= 0 && x < region.size && z < region.size && bottom[z * region.size + x] >= 0;
    };
    std::vector<Engine::Vector3> candidates;
    for (int z = 0; z < region.size; ++z) {
        for (int x = 0; x < region.size; ++x) {
            if (!filled(x, z)) {
                continue;
            }
            float nx = 0, nz = 0;
            if (!filled(x - 1, z)) {
                nx -= 1;
            }
            if (!filled(x + 1, z)) {
                nx += 1;
            }
            if (!filled(x, z - 1)) {
                nz -= 1;
            }
            if (!filled(x, z + 1)) {
                nz += 1;
            }
            float length = std::hypot(nx, nz);
            // 一マス幅の縁は両側の法線が相殺されるので、露出した片側を選ぶ。
            if (length == 0 && (!filled(x - 1, z) || !filled(x + 1, z))) {
                nx = !filled(x - 1, z) ? -1.f : 1.f;
                length = 1;
            } else if (length == 0 && (!filled(x, z - 1) || !filled(x, z + 1))) {
                nz = !filled(x, z - 1) ? -1.f : 1.f;
                length = 1;
            }
            if (length > 0) {
                candidates.push_back({region.x + x + .58f * nx / length, bottom[z * region.size + x] - .3f,
                                      region.z + z + .58f * nz / length});
            }
        }
    }
    return SampleEvenly(candidates, kMaxEdgeSources);
}
// 地形全体の露出面を拾い、床・柱・アーチの高さにも砂埃を分散する。
inline std::vector<Engine::Vector3> FindSurfaces(const StageMap &map, const RotationRegion &region) {
    std::vector<Engine::Vector3> candidates;
    constexpr int kDirections[][3] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    for (int z = region.z; z < region.z + region.size; ++z) {
        for (int x = region.x; x < region.x + region.size; ++x) {
            for (int y = 0; y < map.GetHeight(); ++y) {
                const auto *cell = map.GetCell(x, y, z);
                if (!cell || !cell->isSolid) {
                    continue;
                }
                for (const auto &direction : kDirections) {
                    const auto *neighbor = map.GetCell(x + direction[0], y + direction[1], z + direction[2]);
                    if (!neighbor || !neighbor->isSolid) {
                        candidates.push_back(
                            {x + direction[0] * .56f, y + direction[1] * .56f, z + direction[2] * .56f});
                    }
                }
            }
        }
    }
    return SampleEvenly(candidates, kMaxSurfaceSources);
}
}
