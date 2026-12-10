#pragma once
#include "BlockCatalog.h"
#include "MyMath.h"
#include <optional>

namespace CellVisuals {
enum class ModelSource { Terrain, Wall, Ladder, Bubble, Goal, Door, PSwitch, PBlock, Crumble, Ice, Moving,
                         Key, KeyBlock, Checkpoint, Spike, OnOff, On, Off, CollectibleKey, Count };
enum class Tint { None, Part, Bubble, Switch, Key };
enum class Track { None, Wall, Goal, PSwitch, PBlock, Timed, Crumble, Moving, Enemy };
// モデル・寸法・色の適用・更新先を、ブロック1種類につき1行で定義する。
struct Definition {
    BlockType type;
    ModelSource model;
    float scale = 1;
    bool relativeScale = true;
    bool rotate = false;
    std::optional<ModelSource> alternate;
    int alternateVariant = 1;
    std::optional<BlockType> material;
    Tint tint = Tint::None;
    Track track = Track::None;
    std::optional<Engine::Vector4> color;
};
inline constexpr std::array<Definition, 25> kDefinitions{{
    {.type = BlockType::Ground, .model = ModelSource::Terrain},
    {.type = BlockType::Wall, .model = ModelSource::Terrain, .tint = Tint::Part, .track = Track::Wall},
    {.type = BlockType::Ladder, .model = ModelSource::Ladder, .rotate = true, .tint = Tint::Part},
    {.type = BlockType::BubblePickup, .model = ModelSource::Bubble, .scale = .7f, .tint = Tint::Bubble},
    {.type = BlockType::Goal, .model = ModelSource::Goal, .scale = .8f, .track = Track::Goal},
    {.type = BlockType::Star, .model = ModelSource::Wall},
    {.type = BlockType::Door, .model = ModelSource::Door, .scale = .6f, .relativeScale = false},
    {.type = BlockType::PSwitch,
     .model = ModelSource::PSwitch,
     .scale = .6f,
     .relativeScale = false,
     .track = Track::PSwitch},
    {.type = BlockType::PBlock, .model = ModelSource::PBlock, .tint = Tint::Switch, .track = Track::PBlock},
    {.type = BlockType::PBlockAppears, .model = ModelSource::PBlock, .tint = Tint::Switch},
    {.type = BlockType::TimedBlock, .model = ModelSource::Wall, .track = Track::Timed},
    {.type = BlockType::CrumblingFloor, .model = ModelSource::Crumble, .track = Track::Crumble},
    {.type = BlockType::IceBlock, .model = ModelSource::Ice},
    {.type = BlockType::MovingFloor,
     .model = ModelSource::Moving,
     .rotate = true,
     .track = Track::Moving,
     .color = Engine::Vector4{1, 1, 1, 1}},
    {.type = BlockType::Key,
     .model = ModelSource::Key,
     .alternate = ModelSource::CollectibleKey,
     .material = BlockType::None,
     .tint = Tint::Key},
    {.type = BlockType::KeyBlock, .model = ModelSource::KeyBlock, .material = BlockType::None},
    {.type = BlockType::Checkpoint, .model = ModelSource::Checkpoint, .material = BlockType::None},
    {.type = BlockType::Spike, .model = ModelSource::Spike},
    {.type = BlockType::EnemyWalker,
     .model = ModelSource::Bubble,
     .scale = .6f,
     .track = Track::Enemy,
     .color = Engine::Vector4{.7f, .1f, .7f, 1}},
    {.type = BlockType::EnemyFlyer,
     .model = ModelSource::Bubble,
     .scale = .6f,
     .track = Track::Enemy,
     .color = Engine::Vector4{.8f, .8f, .1f, 1}},
    {.type = BlockType::EnemyChaser,
     .model = ModelSource::Bubble,
     .scale = .6f,
     .track = Track::Enemy,
     .color = Engine::Vector4{.1f, .8f, .8f, 1}},
    {.type = BlockType::OnOffSwitch, .model = ModelSource::OnOff, .tint = Tint::Switch},
    {.type = BlockType::OnBlock, .model = ModelSource::On, .tint = Tint::Switch},
    {.type = BlockType::OffBlock, .model = ModelSource::Off, .tint = Tint::Switch},
    {.type = BlockType::TransparentBlock, .model = ModelSource::Wall},
}};

// 登録をID順の参照表へ展開し、大型ステージでもセルごとの検索を行わない。
constexpr auto BuildIndex() {
    std::array<const Definition *, BlockCatalog::kDefinitions.size()> result{};
    for (const auto &definition : kDefinitions) {
        result[static_cast<size_t>(definition.type)] = &definition;
    }
    return result;
}
inline constexpr auto kIndex = BuildIndex();
constexpr const Definition *Get(BlockType type) {
    const auto index = static_cast<size_t>(type);
    return index < kIndex.size() ? kIndex[index] : nullptr;
}
} // namespace CellVisuals
