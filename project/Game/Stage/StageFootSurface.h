#pragma once
#include "StageMap.h"
#include "../../Engine/Graphics/Particle/ContactSurface.h"
#include <cmath>

namespace StageFootSurface {
// 氷そのものを優先し、屋根の外だけを現在の雨・雪で覆われた床として扱う。
inline Engine::ContactSurface Resolve(const StageMap &map, const Engine::Vector3 &feet, bool snow, bool rain) {
    const int x = static_cast<int>(std::floor(feet.x + .5f));
    const int z = static_cast<int>(std::floor(feet.z + .5f));
    const auto *floor = map.GetCell(x, static_cast<int>(std::floor(feet.y - .1f)), z);
    if (floor && floor->type == BlockType::IceBlock) {
        return Engine::ContactSurface::Ice;
    }
    bool sheltered = false;
    if (snow || rain) {
        for (int y = static_cast<int>(std::floor(feet.y + 2.1f)); y < map.GetHeight(); ++y) {
            const auto *roof = map.GetCell(x, y, z);
            if (roof && roof->isSolid) {
                sheltered = true;
                break;
            }
        }
    }
    if (!sheltered && snow) {
        return Engine::ContactSurface::Snow;
    }
    if (!sheltered && rain) {
        return Engine::ContactSurface::Wet;
    }
    return floor && (floor->type == BlockType::Ground || floor->variant == 100) ? Engine::ContactSurface::Dirt
                                                                                : Engine::ContactSurface::Stone;
}
}
