#pragma once
#include "../Game/Scene/IslandTurnCameraMotion.h"
#include "../Game/Stage/RotationIsland.h"
#include "../Game/Stage/IslandTurnMotion.h"
#include "../Game/Stage/IslandTurnDustSources.h"
#include <cassert>
#include <filesystem>
#include <iostream>

// 巨大地形の四回転・編集保存と、長い回転の終点・カメラ復帰を検証する。
inline void VerifyKingdomEditorData() {
    StageMap limits;
    limits.Initialize(70, 3, 70);
    assert(limits.AddRotationRegion({3, 3, 63, {1, 1, 34}}));
    limits.RemoveLastRotationRegion();
    assert(!limits.AddRotationRegion({3, 3, 65, {1, 1, 34}}));
    assert(!limits.AddRotationRegion({3, 3, 32, {1, 1, 34}}));
    StageMap map;
    assert(map.LoadFromFile("project/Resources/Stages/rotationKingdom.txt"));
    assert(map.GetWidth() == 128 && map.GetHeight() == 32 && map.GetRotationRegions().size() == 3);
    const auto original = map;
    const auto regions = map.GetRotationRegions();
    assert(regions[0].size == 33 && regions[1].size == 25 && regions[2].size == 21);
    for (const auto &region : regions) {
        assert(IslandTurnDustSources::FindEdges(map, region).size() <= IslandTurnDustSources::kMaxEdgeSources);
        assert(IslandTurnDustSources::FindSurfaces(map, region).size() <= IslandTurnDustSources::kMaxSurfaceSources);
        const Engine::Vector3 control{static_cast<float>(region.control.x), region.control.y - .5f,
                                      region.control.z - 1.f};
        for (int quarter = 0; quarter < 4; ++quarter) {
            assert(RotationIsland::Apply(map, control, false, region));
        }
    }
    int keys = 0;
    for (int y = 0; y < map.GetHeight(); ++y) {
        for (int z = 0; z < map.GetDepth(); ++z) {
            for (int x = 0; x < map.GetWidth(); ++x) {
                const auto *a = original.GetCell(x, y, z), *b = map.GetCell(x, y, z);
                assert(a->type == b->type && a->variant == b->variant);
                keys += b->type == BlockType::Key;
            }
        }
    }
    assert(keys == 8);
    std::filesystem::create_directories("generated/kingdom-review");
    map.SaveToFile("generated/kingdom-review/editor-roundtrip.txt");
    StageMap reloaded;
    assert(reloaded.LoadFromFile("generated/kingdom-review/editor-roundtrip.txt") &&
           reloaded.GetRotationRegions()[0].size == 33 && reloaded.GetCustomPart(5));
    for (int hz : {30, 60, 144}) {
        for (int size : {11, 21, 25, 33}) {
            IslandTurnMotion motion;
            motion.Begin(false, size);
            assert(motion.TotalDuration() == IslandTurnMotion::DurationForSize(size));
            for (int frame = 0; frame < hz * 3; ++frame) {
                motion.Advance(1.f / hz);
            }
            assert(!motion.Active() && motion.Progress() == 1 && motion.Angle() == 0);
        }
    }
    IslandTurnCameraMotion camera;
    const IslandTurnCameraMotion::Pose source{{21, 20, 86}, {.7f, 3.13f, 0}, .66f};
    camera.Begin(source, {40, 10, 86}, 33);
    const auto start = camera.Sample(0), middle = camera.Sample(.5f), end = camera.Sample(1);
    assert(camera.Active() && start.position.x == source.position.x && end.position.x == source.position.x &&
           end.rotation.y == source.rotation.y && end.fov == source.fov);
    assert(middle.position.y > source.position.y + 20 && std::isfinite(middle.rotation.y));
    camera.Reset();
    assert(!camera.Active());
    camera.Begin(source, {}, 13);
    assert(!camera.Active());
    std::cout << "PASS: massive kingdom rotations, bounded debris, editor roundtrip, scaled durations and camera restoration\n";
}
