#pragma once
#include "BlockType.h"
#include <array>
#include <cstddef>

namespace BlockCatalog {
// 名称と初期衝突設定はブロックIDで一括管理し、編集・生成で同じ定義を参照する。
struct Definition {
    BlockType type;
    const char *identifier;
    const char *name;
    const char *hint;
    bool solidWhenOff;
    bool solidWhenOn;
};
inline constexpr const char *kPlacementHint = "カーソルを動かして、EnterまたはSpaceで置きます。";
inline constexpr std::array<Definition, 27> kDefinitions{{
    {BlockType::None, "None", "なし", kPlacementHint, false, false},
    {BlockType::Ground, "Ground", "地面", "足元になる地面です。素材も変更できます。", true, true},
    {BlockType::Wall, "Wall", "石・壁", "壁や高い足場を作れます。素材も変更できます。", true, true},
    {BlockType::Ladder, "Ladder", "はしご", "上下の道をつなぎます。Rで向きを変えられます。", false, false},
    {BlockType::Star, "Star", "飾りの星", kPlacementHint, true, true},
    {BlockType::BubblePickup, "BubblePickup", "シャボン玉", "配置用の道具を入れます。中身は下で選べます。", false,
     false},
    {BlockType::Goal, "Goal", "ゴールの星", "鍵を集めたプレイヤーが触れるとクリアします。", false, false},
    {BlockType::PlayerStart, "PlayerStart", "スタート地点", "テストプレイを始める場所です。地面の上に置きます。", false,
     false},
    {BlockType::Door, "Door", "ワープ扉", "同じ番号の扉とつながります。2つ置いて使います。", false, false},
    {BlockType::PSwitch, "PSwitch", "Pスイッチ", kPlacementHint, false, false},
    {BlockType::PBlock, "PBlock", "連動ブロック", kPlacementHint, true, true},
    {BlockType::CrumblingFloor, "CrumblingFloor", "崩れる足場", kPlacementHint, true, true},
    {BlockType::IceBlock, "IceBlock", "氷の足場", kPlacementHint, true, true},
    {BlockType::MovingFloor, "MovingFloor", "動く足場", "移動する足場です。下で移動先を設定します。", true, true},
    {BlockType::Key, "Key", "鍵", "ゴールを開ける鍵です。触れて回収する設定にできます。", false, false},
    {BlockType::KeyBlock, "KeyBlock", "鍵で開く壁", kPlacementHint, true, true},
    {BlockType::Spike, "Spike", "トゲ", kPlacementHint, false, false},
    {BlockType::EnemyWalker, "EnemyWalker", "歩く敵", kPlacementHint, false, false},
    {BlockType::EnemyFlyer, "EnemyFlyer", "飛ぶ敵", kPlacementHint, false, false},
    {BlockType::EnemyChaser, "EnemyChaser", "追いかける敵", kPlacementHint, false, false},
    {BlockType::PBlockAppears, "PBlock (On)", "出現ブロック", kPlacementHint, false, false},
    {BlockType::Checkpoint, "Checkpoint", "再挑戦地点", "落下した後、ここから再挑戦できます。", false, false},
    {BlockType::TimedBlock, "TimedBlock", "時間差の足場", kPlacementHint, false, false},
    {BlockType::OnOffSwitch, "OnOffSwitch", "切替スイッチ", kPlacementHint, false, false},
    {BlockType::OnBlock, "OnBlock", "ONの足場", kPlacementHint, false, true},
    {BlockType::OffBlock, "OffBlock", "OFFの足場", kPlacementHint, true, false},
    {BlockType::TransparentBlock, "TransparentBrock", "透明な壁", kPlacementHint, true, true},
}};
inline constexpr Definition kUnknown{
    static_cast<BlockType>(0xFFFFFFFFu), "Unknown", "ブロック", kPlacementHint, false, false};

// 保存IDと表の並びが食い違った場合は、実行する前にコンパイルで検出する。
constexpr bool Ordered() {
    for (size_t i = 0; i < kDefinitions.size(); ++i) {
        if (static_cast<size_t>(kDefinitions[i].type) != i) {
            return false;
        }
    }
    return true;
}
static_assert(Ordered() && kDefinitions.back().type == BlockType::TransparentBlock);

// 不正なIDにも安全な既定値を返し、配列範囲外へアクセスしない。
constexpr const Definition &Get(BlockType type) {
    const auto index = static_cast<size_t>(type);
    return index < kDefinitions.size() ? kDefinitions[index] : kUnknown;
}
} // namespace BlockCatalog

// 既存の呼び出し口を維持し、保存形式・デバッグ表示名を同じ表から取得する。
inline const char *BlockTypeToString(BlockType type) {
    return BlockCatalog::Get(type).identifier;
}
