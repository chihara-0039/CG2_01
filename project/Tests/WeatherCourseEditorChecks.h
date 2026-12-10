#pragma once
#include "../Game/Stage/RotationIsland.h"
#include <cassert>
#include <filesystem>
#include <iostream>

// 天候・回転範囲・複合パーツと、四回転後のセルを保存再読込でも維持する。
inline void VerifyWeatherCourseEditorData() {
    struct Course {
        const char *file;
        const char *preset;
        int keys;
    };
    const Course courses[] = {{"rainwaterSanctuary.txt", "Rain Sanctuary", 4},
                              {"snowlightSummit.txt", "Snow Observatory", 5}};
    std::filesystem::create_directories("generated/weather-stages");
    for (const auto &course : courses) {
        StageMap map;
        assert(map.LoadFromFile(std::string("project/Resources/Stages/") + course.file));
        assert(map.GetWeatherPresetName() == course.preset && map.GetRotationRegions().size() == 2);
        const StageMap original = map;
        int keys = 0, starts = 0, goals = 0, bubbles = 0, ladders = 0;
        for (int y = 0; y < map.GetHeight(); ++y) {
            for (int z = 0; z < map.GetDepth(); ++z) {
                for (int x = 0; x < map.GetWidth(); ++x) {
                    const auto *cell = map.GetCell(x, y, z);
                    keys += cell->type == BlockType::Key;
                    starts += cell->type == BlockType::PlayerStart;
                    goals += cell->type == BlockType::Goal;
                    ladders += cell->type == BlockType::Ladder;
                    if (cell->type == BlockType::BubblePickup) {
                        ++bubbles;
                        const auto *part = map.GetCustomPart(UnpackBubbleCustomId(cell->variant));
                        assert(part && !part->IsEmpty());
                    }
                }
            }
        }
        assert(keys == course.keys && starts == 1 && goals == 1 && bubbles >= 4 && ladders >= 4);
        for (const auto &region : original.GetRotationRegions()) {
            // 固定島の台座からなら回転でき、領域内なら開始を拒否する。
            const Engine::Vector3 control{static_cast<float>(region.control.x), region.control.y - .5f,
                                          region.control.z - 1.f};
            assert(!RotationIsland::Apply(map, {static_cast<float>(region.x), 30, static_cast<float>(region.z)}, false,
                                          region));
            for (int turn = 0; turn < 4; ++turn) {
                assert(RotationIsland::Apply(map, control, false, region));
            }
        }
        for (int y = 0; y < map.GetHeight(); ++y) {
            for (int z = 0; z < map.GetDepth(); ++z) {
                for (int x = 0; x < map.GetWidth(); ++x) {
                    const auto *before = original.GetCell(x, y, z), *after = map.GetCell(x, y, z);
                    assert(before->type == after->type && before->variant == after->variant);
                }
            }
        }
        const auto saved = std::string("generated/weather-stages/editor-") + course.file;
        map.SaveToFile(saved);
        StageMap restored;
        assert(restored.LoadFromFile(saved) && restored.GetWeatherPresetName() == course.preset &&
               restored.GetRotationRegions().size() == 2 && restored.GetCustomPart(5) &&
               !restored.GetCustomPart(5)->IsEmpty());
    }
    std::cout << "PASS: rainy and snowy courses preserve weather, keys, custom parts and both editor-native rotations\n";
}
