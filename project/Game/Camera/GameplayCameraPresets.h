#pragma once
#include <array>
#include <string_view>

namespace GameplayCameraPresets {
enum class DistanceUnit { StageSize, World };
// コースごとの数値と単位だけを保持し、カメラへ適用する手順は共通にする。
struct Preset {
    int stage;
    float angle, pitch, distance, height, fov, pivotYRate;
    bool wallTransparency;
    float wallAlpha;
    DistanceUnit unit = DistanceUnit::StageSize;
};
inline constexpr Preset kDefault{-1, .785f, .60f, 2.f, 1.20f, .50f, .35f, false, 0};
inline constexpr std::array<Preset, 6> kCatalog{{
    {0, 5.55f, .78f, 1.55f, .90f, .55f, .45f, false, 1},
    {1, .78f, .72f, 1.85f, 1.10f, 1.f, .38f, true, .50f},
    {2, .785f, .68f, 2.25f, 1.35f, .55f, .40f, false, 0},
    {3, .785f, .75f, 2.40f, 1.45f, .60f, .45f, false, 0},
    {7, 5.55f, .78f, .60f, .48f, .60f, .35f, false, 1},
    // 大型マップでは、地形サイズに掛けずワールド単位で足元を見せる。
    {8, 2.f, .72f, 22.f, 16.f, .66f, .35f, false, 1, DistanceUnit::World},
}};

struct Course {
    std::string_view file;
    int preset;
};
inline constexpr std::array<Course, 16> kCourses{{
    {"rotationCitadel.txt", 8},
    {"rotationKingdom.txt", 8},
    {"rainwaterSanctuary.txt", 8},
    {"snowlightSummit.txt", 8},
    {"rotationHarbor.txt", 7},
    {"expeditionGrandTour.txt", 7},
    {"beginnerTrail.txt", 7},
    {"mechanismGardens.txt", 7},
    {"skylineRelay.txt", 7},
    {"tutorial.txt", 0},
    {"gameStage01.txt", 1},
    {"gameStage02.txt", 2},
    {"stage04.txt", 3},
    {"new_stage_03.txt", 4},
    {"stage_03 .txt", 5},
    {"dioramaRuins.txt", 6},
}};

// 並び替えられたステージも、番号ではなくファイル名から意図した画角を選ぶ。
constexpr int ForCourse(const std::string_view &file, int fallback) {
    for (const auto &course : kCourses) {
        if (course.file == file) {
            return course.preset;
        }
    }
    return fallback;
}

// 未登録ステージも、同じ標準設定で安全に開始する。
constexpr const Preset &Get(int stage) {
    for (const auto &preset : kCatalog) {
        if (preset.stage == stage) {
            return preset;
        }
    }
    return kDefault;
}
} // namespace GameplayCameraPresets
