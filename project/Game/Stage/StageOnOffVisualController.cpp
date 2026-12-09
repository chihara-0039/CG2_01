#include "StageOnOffVisualController.h"

#include "Object3d.h"
#include "SwitchColorCatalog.h"

// StageMapのON/OFF状態に応じて、描画オブジェクトの色を更新する。
std::vector<Object3d *> StageOnOffVisualController::Apply(const StageMap &stageMap,
                                                          const std::vector<std::unique_ptr<Object3d>> &objects) {

    // 変更があったオブジェクトのポインタを返す。
    std::vector<Object3d *> dirtyObjects;
    const bool isOn = stageMap.IsOnState();
    size_t objIndex = 0;

    // StageMapのセル順と描画オブジェクト配列の順番を同期させて色だけ更新する。
    for (int y = 0; y < stageMap.GetHeight(); ++y) {
        for (int z = 0; z < stageMap.GetDepth(); ++z) {
            for (int x = 0; x < stageMap.GetWidth(); ++x) {
                const MapCell *cell = stageMap.GetCell(x, y, z);
                if (!cell || cell->type == BlockType::None) {
                    continue;
                }

                // オブジェクト配列のインデックスが範囲外になったら終了する。
                if (objIndex >= objects.size()) {
                    return dirtyObjects;
                }

                Object3d *obj = objects[objIndex].get();
                if (!obj) {
                    // 空きスロットがあっても、セルとオブジェクトの対応順は崩さない。
                    ++objIndex;
                    continue;
                }

                // 旧比較経路も、通常経路と同じ配色定義を参照する。
                if (cell->type == BlockType::OnOffSwitch || cell->type == BlockType::OnBlock || cell->type == BlockType::OffBlock) {
                    if (const auto color = SwitchColors::Get(cell->type, isOn, cell->isSolid)) {
                        obj->SetColor(*color);
                        dirtyObjects.push_back(obj);
                    }
                }

                ++objIndex;
            }
        }
    }

    return dirtyObjects;
}
