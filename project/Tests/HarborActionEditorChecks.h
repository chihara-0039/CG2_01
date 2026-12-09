#pragma once
#include "../Game/Stage/HarborActionGuide.h"

// 導入コースをエディタで保存し直しても、アクション地形・回転・複合パーツを保つ。
inline void VerifyHarborActionEditorData() {
    StageMap original;
    assert(original.LoadFromFile("project/Resources/Stages/rotationHarbor.txt"));
    assert(original.GetLoadedFileName() == "rotationHarbor.txt" && original.GetWidth() == 54);
    assert(original.GetRotationRegions().size() == 1);
    int keys = 0, checkpoints = 0, bubbles = 0;
    for (int y = 0; y < original.GetHeight(); ++y) {
        for (int z = 0; z < original.GetDepth(); ++z) {
            for (int x = 0; x < original.GetWidth(); ++x) {
                const auto *cell = original.GetCell(x, y, z);
                keys += cell->type == BlockType::Key;
                checkpoints += cell->type == BlockType::Checkpoint;
                if (cell->type == BlockType::BubblePickup) {
                    ++bubbles;
                    const auto *part = original.GetCustomPart(UnpackBubbleCustomId(cell->variant));
                    assert(part && !part->IsEmpty());
                }
            }
        }
    }
    assert(keys == 3 && checkpoints == 2 && bubbles == 3);
    std::filesystem::create_directories("generated/action-course-review-20261209");
    original.SaveToFile("generated/action-course-review-20261209/editor-roundtrip.txt");
    StageMap restored;
    assert(restored.LoadFromFile("generated/action-course-review-20261209/editor-roundtrip.txt"));
    assert(restored.GetWidth() == original.GetWidth() && restored.GetHeight() == original.GetHeight() &&
           restored.GetDepth() == original.GetDepth() && restored.GetRotationRegions().size() == 1);
    for (int y = 0; y < original.GetHeight(); ++y) {
        for (int z = 0; z < original.GetDepth(); ++z) {
            for (int x = 0; x < original.GetWidth(); ++x) {
                const auto *a = original.GetCell(x, y, z), *b = restored.GetCell(x, y, z);
                assert(a->type == b->type && a->variant == b->variant && a->rotationX == b->rotationX &&
                       a->rotationY == b->rotationY);
            }
        }
    }
    // 読込失敗と編集用コピーでも、別のステージ向け案内へ誤って切り替わらない。
    assert(!original.LoadFromFile("generated/action-course-review-20261209/missing-course.txt"));
    assert(original.GetLoadedFileName() == "rotationHarbor.txt");
    assert(HarborActionGuide::At(original.GetLoadedFileName(), {35, 1.5f, 12}) == 2);
    assert(HarborActionGuide::At(restored.GetLoadedFileName(), {35, 1.5f, 12}) == -1);
    std::cout << "PASS: action harbor preserves all editor cells, rotation, keys, checkpoints and bubble parts\n";
}
