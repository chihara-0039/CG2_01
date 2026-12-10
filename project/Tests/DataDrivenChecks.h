#pragma once
#include "../Game/Block/BlockInventory.h"
#include "../Game/Camera/GameplayCameraPresets.h"
#include "../Game/Stage/BlockMaterialCatalog.h"
#include "../Game/Stage/StageEditorLabels.h"
#include "../Game/Stage/StageTransparencyPolicy.h"
#include "../Engine/Graphics/PostEffectCatalog.h"
#include "../Engine/Graphics/Particle/ParticleAppearanceCatalog.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <set>

// 種類別の在庫が混ざらず、失敗した操作が他の枠へ影響しないことを確認する。
inline void VerifyDataDrivenInventory() {
    constexpr BlockType kTypes[] = {BlockType::Wall, BlockType::Ladder, BlockType::IceBlock, BlockType::MovingFloor,
                                    BlockType::CrumblingFloor};
    BlockInventory inventory;
    inventory.Initialize(0);
    assert(!inventory.HasBlock() && inventory.GetBlockCount() == 0);
    for (int i = 0; i < 5; ++i) {
        inventory.AddBlock(kTypes[i], i + 2);
    }
    assert(inventory.GetBlockCount() == 20);
    for (int i = 0; i < 5; ++i) {
        assert(!inventory.ConsumeBlock(kTypes[i], i + 3));
        assert(inventory.GetBlockCount(kTypes[i]) == i + 2);
        assert(inventory.ConsumeBlock(kTypes[i], i + 2));
        assert(!inventory.HasBlock(kTypes[i]));
    }
    assert(!inventory.HasBlock());
    for (int id = 1; id <= 5; ++id) {
        inventory.AddBlock(BlockType::Ground, id, id);
        assert(inventory.GetBlockCount(BlockType::Ground, id) == id);
        assert(inventory.ConsumeBlock(BlockType::Wall, id, id));
    }
    const auto invalid = static_cast<BlockType>(9999);
    for (const auto type : {invalid, BlockType::Ground, BlockType::None, BlockType::Goal}) {
        inventory.AddBlock(type, 100);
        assert(inventory.GetBlockCount(type) == 0 && !inventory.ConsumeBlock(type));
    }
    inventory.AddBlock(BlockType::Wall, -1);
    inventory.AddBlock(BlockType::Ladder, 0);
    assert(inventory.GetBlockCount() == 0 && !inventory.ConsumeBlock(BlockType::Wall, 0));
    // 古い制作ツールの初期個数と範囲外customIdの扱いも変えない。
    inventory.Initialize(-1);
    assert(inventory.GetBlockCount() == 990);
    inventory.Initialize(3);
    assert(inventory.GetBlockCount() == 894 && inventory.GetBlockCount(BlockType::Wall) == 3);
    inventory.Initialize(0);
    inventory.AddBlock(BlockType::Wall, 2, 6);
    assert(inventory.GetBlockCount(BlockType::Wall) == 2 && inventory.GetBlockCount(BlockType::Wall, 6) == 2);
    std::cout << "PASS: data-driven inventory preserves all five types, custom priority, defaults and rejected operations\n";
}

// IDごとの保存互換性、ON/OFFの衝突、可視設定と境界の既定値を検証する。
inline void VerifyDataDrivenBlocks() {
    StageMap map;
    map.Initialize(4, 4, 4);
    constexpr BlockType kSolidTypes[] = {
        BlockType::Ground,     BlockType::Wall,     BlockType::Star,   BlockType::CrumblingFloor,
        BlockType::IceBlock,   BlockType::KeyBlock, BlockType::PBlock, BlockType::TransparentBlock,
        BlockType::MovingFloor};
    for (bool on : {false, true}) {
        if (map.IsOnState() != on) {
            map.ToggleOnState();
        }
        for (int id = 0; id <= 26; ++id) {
            const auto type = static_cast<BlockType>(id);
            map.SetBlock(1, 1, 1, type);
            const bool solid = std::find(std::begin(kSolidTypes), std::end(kSolidTypes), type) != std::end(kSolidTypes);
            const bool expected = solid || (type == BlockType::OnBlock && on) || (type == BlockType::OffBlock && !on);
            assert(map.GetCell(1, 1, 1)->isSolid == expected);
            assert(std::strlen(BlockTypeToString(type)) > 0 && std::strlen(StageEditorLabels::Name(type)) > 0);
        }
    }
    assert(std::strcmp(BlockTypeToString(BlockType::TransparentBlock), "TransparentBrock") == 0);
    assert(std::strcmp(BlockTypeToString(static_cast<BlockType>(9999)), "Unknown") == 0);
    assert(std::strcmp(StageEditorLabels::Name(static_cast<BlockType>(9999)), "ブロック") == 0);
    map.SetBlock(1, 1, 1, BlockType::MovingFloor, 0);
    assert(map.GetCell(1, 1, 1)->moveOffset.z == 3);
    map.SetBlock(1, 1, 1, BlockType::MovingFloor, 9 | (12 << 8) | (13 << 16));
    const auto offset = map.GetCell(1, 1, 1)->moveOffset;
    assert(offset.x == -1 && offset.y == 2 && offset.z == 3);
    assert(BlockMaterials::Get(BlockType::IceBlock).metallic == .7f);
    assert(BlockMaterials::Get(BlockType::TransparentBlock).alpha == .35f);
    assert(BlockMaterials::Get(BlockType::BubblePickup).emissive == 20);
    assert(BlockMaterials::Get(static_cast<BlockType>(9999)).shininess == .3f);
    assert(StageTransparencyPolicy::IsTransparencyArea(1, 6, 1, 6));
    assert(StageTransparencyPolicy::IsTransparencyArea(1, 15, 3, 6));
    assert(!StageTransparencyPolicy::IsTransparencyArea(1, 5, 1, 6));
    assert(!StageTransparencyPolicy::IsTransparencyArea(1, 15, 4, 6));
    assert(!StageTransparencyPolicy::IsTransparencyArea(1, 15, 3, 7));
    assert(!StageTransparencyPolicy::IsTransparencyArea(0, 6, 1, 6));
    std::cout << "PASS: all 27 block IDs retain collision defaults and labels; material, variant and transparency boundaries preserved\n";
}

// 描画リソースを作らずに、全シェーダーと定数スロットの登録・不正IDの処理を確認する。
inline void VerifyDataDrivenGraphicsDefinitions() {
    std::set<std::wstring> shaders;
    for (const auto &effect : Engine::PostEffects::kCatalog) {
        assert(effect.constantSlot < 6 && effect.name[0]);
        assert(std::filesystem::exists(std::filesystem::path("project") / effect.shader));
        assert(shaders.insert(effect.shader).second);
    }
    assert(Engine::PostEffects::Get(3).constantSlot == 1 && Engine::PostEffects::Get(8).constantSlot == 2);
    assert(Engine::PostEffects::Get(8).usesDepth && !Engine::PostEffects::Get(7).usesDepth);
    assert(Engine::PostEffects::Get(9).constantSlot == 3 && Engine::PostEffects::Get(10).constantSlot == 4);
    assert(Engine::PostEffects::Get(11).constantSlot == 5 && Engine::PostEffects::Get(12).constantSlot == 0);
    assert(Engine::PostEffects::Index(-1) == 0 && Engine::PostEffects::Index(13) == 0 &&
           Engine::PostEffects::Index(std::numeric_limits<int>::max()) == 0);
    assert(GameplayCameraPresets::Get(0).angle == 5.55f && GameplayCameraPresets::Get(1).wallAlpha == .5f);
    assert(GameplayCameraPresets::Get(7).distance == .6f);
    const auto &large = GameplayCameraPresets::Get(8);
    assert(large.unit == GameplayCameraPresets::DistanceUnit::World && large.distance == 22 && large.height == 16);
    assert(GameplayCameraPresets::Get(-1).fov == .5f && GameplayCameraPresets::Get(100).distance == 2);
    assert(Engine::ParticleAppearance::ForSurface(Engine::ContactSurface::Snow).lift == 1.4f);
    assert(Engine::ParticleAppearance::ForSurface(Engine::ContactSurface::Stone).color.w == .34f);
    assert(Engine::ParticleAppearance::ForSurface(static_cast<Engine::ContactSurface>(-1)).color.x == .62f);
    std::cout << "PASS: 13 shader registrations and root slots, six camera presets and surface appearance retain valid defaults\n";
}
