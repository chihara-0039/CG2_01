#pragma once
#include "StageMap.h"
#include <array>

struct PlacementPreviewState {
    std::array<int, 3> cursor{};
    BlockType type = BlockType::None;
    int customId = 0;
    int validity = 0;
    bool miniature = false;
    float rotation = 0;
    std::array<float, 3> color{1, 1, 1};
    std::array<float, 3> scale{1, 1, 1};
    static constexpr int kShapeCellCount =
        StageGrid::kCustomPartSize * StageGrid::kCustomPartSize * StageGrid::kCustomPartSize;
    std::array<BlockType, kShapeCellCount> shape{};
    bool operator==(const PlacementPreviewState &) const = default;
    // 同じ描画を省けるか、カーソル・パーツ・地形・材質を項目名で比較する。
    static PlacementPreviewState Make(const StageMap &map, const Int3 &cursor, BlockType type, int customId,
                                      float rotation, int validity, bool miniature, const Engine::Vector3 &scale) {
        PlacementPreviewState key;
        key.cursor = {cursor.x, cursor.y, cursor.z};
        key.type = type;
        key.customId = customId;
        key.validity = validity;
        key.miniature = miniature;
        key.rotation = rotation;
        key.scale = {scale.x, scale.y, scale.z};
        if (customId >= 1 && customId <= StageGrid::kCustomPartCount) {
            const auto *part = map.GetCustomPart(customId);
            key.color = {part->colorR, part->colorG, part->colorB};
            size_t index = 0;
            for (const auto &layer : part->cells) {
                for (const auto &row : layer) {
                    for (const auto &cell : row) {
                        key.shape[index++] = cell.type;
                    }
                }
            }
        }
        return key;
    }
};
