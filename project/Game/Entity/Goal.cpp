#include "Goal.h"
#include "../Collision/StageCellBounds.h"
#include <cmath>

// プレイヤーとゴールの位置を比較し、到達範囲に入ったか判定する。
bool Goal::Check(const Engine::Vector3 &pos, const Engine::Vector3 &radius, const StageMap &map) {
    // StageMap の整数座標はブロック中心。プレイヤーは足元基準のAABBとして、
    // 実際に重なっている全セルを調べる。角だけの点判定では、見た目では星に
    // 触れていても中心を取りこぼすことがあった。
    const auto [minX, maxX, minY, maxY, minZ, maxZ] = StageCollision::PlayerCells(pos, radius);

    for (int gy = minY; gy <= maxY; ++gy) {
        for (int gz = minZ; gz <= maxZ; ++gz) {
            for (int gx = minX; gx <= maxX; ++gx) {
                const MapCell *cell = map.GetCell(gx, gy, gz);
                if (cell && cell->type == BlockType::Goal) {
                    return true;
                }
            }
        }
    }
    return false;
}
