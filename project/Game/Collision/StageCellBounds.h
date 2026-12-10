#pragma once
#include "MyMath.h"
#include "../Stage/StageGridMetrics.h"
#include <cmath>

namespace StageCollision {
struct CellBounds {
    int minX, maxX, minY, maxY, minZ, maxZ;
};
// 足元基準のプレイヤーAABBから、実際に重なるセル範囲を求める。
// 整数座標をセル中心とし、上端だけに触れる隣のセルは含めない。
inline CellBounds PlayerCells(const Engine::Vector3 &position, const Engine::Vector3 &radius) {
    constexpr float boundaryEpsilon = .0001f;
    return {static_cast<int>(std::floor(position.x - radius.x + StageGrid::kHalfCell)),
            static_cast<int>(std::floor(position.x + radius.x + StageGrid::kHalfCell - boundaryEpsilon)),
            static_cast<int>(std::floor(position.y + StageGrid::kHalfCell)),
            static_cast<int>(std::floor(position.y + radius.y * 2.f + StageGrid::kHalfCell - boundaryEpsilon)),
            static_cast<int>(std::floor(position.z - radius.z + StageGrid::kHalfCell)),
            static_cast<int>(std::floor(position.z + radius.z + StageGrid::kHalfCell - boundaryEpsilon))};
}
} // namespace StageCollision
