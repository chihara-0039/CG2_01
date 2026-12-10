#pragma once
#include "../Game/Scene/GameAdjustments.h"
#include "InputTestPlayback.h"
#include "json.hpp"
#include <fstream>
#include <functional>
#include <chrono>

// 検証専用ファイルを読み、実際のPlayerとCameraへ異なる値が届くことを確認する。
inline bool VerifyAdjustmentRuntime(GameAdjustments &settings, Player &player, GameplayCameraController &controller,
                                    Engine::Camera &camera, const std::function<void()> &apply) {
    using Json = nlohmann::json;
    const std::filesystem::path folder = "../generated/external-adjustments-20261210";
    std::filesystem::create_directories(folder);
    std::ifstream original(GameAdjustments::kFile);
    const auto source = Json::parse(original);
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto file = folder / ("runtime-fixture-" + std::to_string(stamp) + ".json");
    auto fixture = source;
    fixture["values"]["player"]["jumpSpeed"] = .3;
    fixture["values"]["player"]["walkScale"] = .9;
    fixture["values"]["camera_stage_0"]["fov"] = .72;
    std::ofstream(file) << fixture.dump(2);

    StageMap map;
    map.Initialize(20, 8, 20);
    for (int z = 0; z < 20; ++z) {
        for (int x = 0; x < 20; ++x) {
            map.EditCell({x, 0, z}, [](MapCell &cell) { cell.type = BlockType::Wall; cell.isSolid = true; });
        }
    }
    Engine::Input playback;
    const auto tick = [&](float horizontal, bool jump) {
        InputTestPlayback::Advance(playback, horizontal, 0, jump ? std::initializer_list<BYTE>{DIK_SPACE} : std::initializer_list<BYTE>{});
        player.Update(&playback, map, 0, Engine::Math::MakeIdentity4x4(), nullptr, true, true);
    };
    const auto measure = [&]() {
        player.SetExternalCollisionBoxes(nullptr);
        player.SetStageCollisionEnabled(true);
        player.SetRespawnPosition({5, 1.5f, 5});
        player.Respawn();
        for (int i = 0; i < 40; ++i) {
            tick(0, false);
        }
        const float floor = player.GetPosition().y;
        tick(0, true);
        const float rise = player.GetPosition().y - floor;
        player.Respawn();
        for (int i = 0; i < 40; ++i) {
            tick(0, false);
        }
        for (int i = 0; i < 20; ++i) {
            tick(.5f, false);
        }
        return Engine::Vector2{rise, player.GetPosition().x - 5};
    };
    const bool initialLoad = settings.Load();
    apply();
    const auto baseline = measure();
    const bool loaded = settings.Load(file);
    apply();
    const auto adjusted = measure();
    controller.ResetCamera(&camera, &player, map, 0);
    const bool cameraChanged = std::abs(controller.GetFov() - .72f) < .0001f && std::abs(camera.GetFov() - .72f) < .0001f;
    const bool playerChanged = adjusted.x > baseline.x + .08f && adjusted.y > baseline.y * 1.5f;
    const bool restored = settings.Load();
    apply();
    const auto restoredMotion = measure();
    const bool baselineRestored = std::abs(restoredMotion.x - baseline.x) < .0001f &&
                                  std::abs(restoredMotion.y - baseline.y) < .0001f;
    const bool ok = initialLoad && loaded && cameraChanged && playerChanged && restored && baselineRestored;
    std::ofstream(folder / "runtime-adjustments.json") << Json{{"success", ok}, {"loadedExternalFile", loaded},
        {"actualPlayerChanged", playerChanged}, {"actualCameraChanged", cameraChanged},
        {"baselineRestored", baselineRestored}, {"baselineJumpFrameRise", baseline.x},
        {"adjustedJumpFrameRise", adjusted.x}, {"baselineWalkDistance", baseline.y},
        {"adjustedWalkDistance", adjusted.y}}.dump(2);
    return ok;
}
