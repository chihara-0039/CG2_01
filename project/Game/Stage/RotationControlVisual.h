#pragma once
#include "StageMap.h"

namespace RotationControlVisual {
// 壁・旧スイッチのうち、登録済みの正確な操作点だけを専用台座へ置き換える。
inline bool UsesPedestal(const StageMap &map, const Int3 &index) {
    const auto *cell = map.GetCell(index);
    if (!cell || (cell->type != BlockType::Wall && cell->type != BlockType::OnOffSwitch &&
                  cell->type != BlockType::PSwitch)) {
        return false;
    }
    const auto same = [&](const Int3 &control) {
        return control.x == index.x && control.y == index.y && control.z == index.z;
    };
    for (const auto &region : map.GetRotationRegions()) {
        if (same(region.control) || (region.alternate.x >= 0 && same(region.alternate))) {
            return true;
        }
    }
    return false;
}
}
