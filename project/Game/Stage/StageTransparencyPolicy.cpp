#include "StageTransparencyPolicy.h"
#include <array>

namespace {
struct Region {
    int stage;
    int minX, maxX, minY, maxY, minZ, maxZ;
};
// 透過対象の通路は範囲データで追加する。記載のないステージは通常表示。
constexpr std::array<Region, 1> kRegions{{{1, 6, 15, 1, 3, 6, 6}}};
}

// ステージ番号と全軸の範囲を同じ手順で照合する。
bool StageTransparencyPolicy::IsTransparencyArea(int stageIndex, int x, int y, int z) {
    for (const auto &region : kRegions) {
        if (stageIndex == region.stage && x >= region.minX && x <= region.maxX &&
            y >= region.minY && y <= region.maxY && z >= region.minZ && z <= region.maxZ) {
            return true;
        }
    }
    return false;
}
