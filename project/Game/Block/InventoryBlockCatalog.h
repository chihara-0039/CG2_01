#pragma once
#include "../Stage/BlockType.h"
#include "MyMath.h"
#include <array>

namespace InventoryBlocks {
// 通常在庫の並び・UI表記・ショートカット・色を、同じパーツ定義へ集める。
struct Definition {
    BlockType type;
    const char *label;
    int shortcut;
    Engine::Vector3 tint;
};
inline constexpr std::array<Definition, 5> kCatalog{{
    {BlockType::Wall, "BLOCK", 6, {1, 1, 1}},
    {BlockType::Ladder, "LADDER", 7, {1, 1, 1}},
    {BlockType::IceBlock, "ICE", 8, {.5f, .85f, 1}},
    {BlockType::MovingFloor, "MOVING", 9, {.9f, .65f, .4f}},
    {BlockType::CrumblingFloor, "CRUMBLE", 0, {1, 1, 1}},
}};
inline constexpr int kCustomSlots = 5;

// 配置できない種類は在庫へ混ぜず、未登録を表す-1を返す。
constexpr int Index(BlockType type) {
    for (size_t i = 0; i < kCatalog.size(); ++i) {
        if (kCatalog[i].type == type) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 標準パーツだけに存在する表示設定を取得する。
constexpr const Definition *Find(BlockType type) {
    const int index = Index(type);
    return index >= 0 ? &kCatalog[index] : nullptr;
}
} // namespace InventoryBlocks
