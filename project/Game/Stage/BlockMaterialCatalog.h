#pragma once
#include "BlockCatalog.h"

namespace BlockMaterials {
struct Material {
    float shininess = .3f;
    float metallic = 0;
    float emissive = 0;
    float alpha = 1;
};
struct Entry {
    BlockType type;
    Material material;
};
// 見た目だけが異なるブロックを、同じマテリアル設定手順へ渡す。
inline constexpr std::array<Entry, 13> kEntries{{
    {BlockType::Wall, {.4f, 0, 0}},
    {BlockType::TransparentBlock, {.4f, 0, 0, .35f}},
    {BlockType::Ladder, {.5f, .2f, 0}},
    {BlockType::IceBlock, {.95f, .7f, .1f}},
    {BlockType::Goal, {.8f, .5f, .7f}},
    {BlockType::Star, {.8f, .5f, .7f}},
    {BlockType::CrumblingFloor, {.15f, 0, 0}},
    {BlockType::MovingFloor, {.7f, .4f, 0}},
    {BlockType::PSwitch, {.8f, .3f, .4f}},
    {BlockType::PBlock, {.8f, .3f, .4f}},
    {BlockType::BubblePickup, {1, 0, 20}},
    {BlockType::Ground, {.3f, 0, 0}},
    {BlockType::None, {.3f, 0, 0}},
}};

// 疎な定義をコンパイル時にID順の表へ広げ、オブジェクト生成時は直接参照する。
constexpr auto BuildCatalog() {
    std::array<Material, BlockCatalog::kDefinitions.size()> result{};
    for (const auto &entry : kEntries) {
        result[static_cast<size_t>(entry.type)] = entry.material;
    }
    return result;
}
inline constexpr auto kCatalog = BuildCatalog();
inline constexpr Material kDefault{};

constexpr const Material &Get(BlockType type) {
    const auto index = static_cast<size_t>(type);
    return index < kCatalog.size() ? kCatalog[index] : kDefault;
}
} // namespace BlockMaterials
