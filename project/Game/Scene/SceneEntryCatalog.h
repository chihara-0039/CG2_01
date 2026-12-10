#pragma once
#include "SceneType.h"
#include "MyMath.h"
#include <array>
#include <optional>

namespace SceneEntries {
struct CameraPose {
    Engine::Vector3 position;
    Engine::Vector3 rotation;
    std::optional<float> fov;
};
struct OrbitPose {
    Engine::Vector3 focus;
    float distance;
    Engine::Vector3 angles;
    bool useEffectPosition = false;
};
struct TerrainPose {
    Engine::Vector3 position;
    Engine::Vector3 scale;
};
// 入場時の初期化項目を組み合わせる。新しいシーンもこの設定だけで共通処理へ渡せる。
struct Definition {
    SceneType type;
    int postEffect = 12;
    bool resetTitle = false;
    bool resetGoal = false;
    bool resetResult = false;
    bool resetFootsteps = false;
    std::optional<CameraPose> camera;
    std::optional<Engine::Vector4> clearColor;
    bool initializePostProcess = false;
    bool initializeSkinning = false;
    bool initializeTerrain = false;
    bool frameStage = false;
    bool resetEffects = false;
    std::optional<bool> showObjects;
    std::optional<bool> showTerrain;
    std::optional<OrbitPose> orbit;
    std::optional<TerrainPose> terrain;
};
inline constexpr std::array<Definition, 10> kCatalog{{
    {.type = SceneType::Title,
     .resetTitle = true,
     .resetGoal = true,
     .clearColor = Engine::Vector4{.26f, .61f, .94f, 1}},
    {.type = SceneType::StageSelect, .camera = CameraPose{{0, 14, -26}, {.25f, 0, 0}, .75f}},
    {.type = SceneType::GameClear, .resetResult = true, .camera = CameraPose{{0, 2, -20}, {.25f, 0, 0}, std::nullopt}},
    {.type = SceneType::GamePlay, .resetFootsteps = true},
    {.type = SceneType::PostEffectShowcase,
     .postEffect = 0,
     .initializePostProcess = true,
     .initializeTerrain = true,
     .orbit = OrbitPose{{0, 1, 0}, 7, {.35f, 0, 0}}},
    {.type = SceneType::DebugView, .initializeTerrain = true, .showObjects = true, .showTerrain = true},
    {.type = SceneType::StageEditor, .frameStage = true},
    {.type = SceneType::EffectPreview,
     .initializeTerrain = true,
     .resetEffects = true,
     .orbit = OrbitPose{{}, 4, {.25f, 0, 0}, true}},
    {.type = SceneType::EffectShowcase,
     .initializeTerrain = true,
     .resetEffects = true,
     .orbit = OrbitPose{{}, 4, {.25f, 0, 0}, true}},
    {.type = SceneType::SkinningEditor,
     .initializeSkinning = true,
     .initializeTerrain = true,
     .showTerrain = true,
     .orbit = OrbitPose{{0, 1, 0}, 3.5f, {.1f, 0, 0}},
     .terrain = TerrainPose{{0, -.45f, 0}, {.22f, .22f, .22f}}},
}};
inline constexpr Definition kDefault{.type = SceneType::DebugView};

// 設定のないシーンは共通設定だけで開始する。
constexpr const Definition &Get(SceneType type) {
    for (const auto &definition : kCatalog) {
        if (definition.type == type) {
            return definition;
        }
    }
    return kDefault;
}
} // namespace SceneEntries
