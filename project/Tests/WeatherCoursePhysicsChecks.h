#pragma once
#include "../Game/Environment/WeatherPresetManager.h"

// 配置なしの連続入力で、天候2コースの回転・登頂・全鍵回収を検証する。
inline void VerifyWeatherCoursePhysics(const auto &trial, const auto &tick, const auto &move) {
    const auto run = [&](const char *file, const char *presetName, const Engine::Vector3 &start, const auto &route) {
        return [&, file, presetName, start, route](StageMap &map, Player &player, Engine::Input &input) {
            if (!map.LoadFromFile(std::string("Resources/Stages/") + file) || map.GetRotationRegions().size() != 2) {
                return false;
            }
            const auto *weather = WeatherPresetManager::GetInstance().GetPresetByName(presetName);
            if (map.GetWeatherPresetName() != presetName || !weather || weather->dayNightEnabled ||
                !weather->particleEnabled) {
                return false;
            }
            player.SetRespawnPosition(start);
            player.Respawn();
            for (int frame = 0; frame < 4; ++frame) {
                tick(map, player, input, 0, 0, {});
            }
            const auto go = [&](float x, float y, float z, bool jump = false) {
                return move(map, player, input, Engine::Vector3{x, y, z}, jump);
            };
            const auto climb = [&](float top) {
                for (int frame = 0; frame < 180; ++frame) {
                    if (!tick(map, player, input, 0, -.95f, {})) {
                        return false;
                    }
                    if (player.GetPosition().y > top + .4f && !player.IsOnLadder()) {
                        return true;
                    }
                }
                return false;
            };
            const auto turn = [&](int index) {
                const auto &region = map.GetRotationRegions()[index];
                return RotationIsland::NearestControl(map, player.GetPosition()) == index &&
                       RotationIsland::Apply(map, player.GetPosition(), false, region);
            };
            return route(go, climb, turn) && player.GetCollectedLevelKeys() == (presetName == std::string("Rain Sanctuary") ? 4 : 5);
        };
    };
    trial("rain sanctuary continuous four-key route without placed blocks",
          run("rainwaterSanctuary.txt", "Rain Sanctuary", {6, 3.5f, 35},
              [](const auto &go, const auto &climb, const auto &turn) {
                  return go(8, 3.5f, 35) && go(8, 3.5f, 43) && go(8, 3.5f, 34) && go(16, 3.5f, 35) &&
                         turn(0) && go(17.2f, 3.5f, 34) && go(19.2f, 3.5f, 34, true) && go(24, 3.5f, 34) &&
                         go(29.2f, 3.5f, 34) && go(31.2f, 3.5f, 34, true) && go(38, 3.5f, 34) &&
                         go(38, 3.5f, 29) && go(38, 3.5f, 34) && go(41, 3.5f, 35) && turn(1) &&
                         go(42.2f, 3.5f, 34) && go(44.2f, 3.5f, 34, true) && go(54.2f, 3.5f, 34) &&
                         go(56.2f, 3.5f, 34, true) && go(60, 3.5f, 34) && climb(7) && go(60, 7.5f, 29) &&
                         go(62, 7.5f, 29);
              }));
    trial("snow observatory continuous five-key climb without placed blocks",
          run("snowlightSummit.txt", "Snow Observatory", {8, 4.5f, 52},
              [](const auto &go, const auto &climb, const auto &turn) {
                  return go(8, 4.5f, 42) && go(18, 4.5f, 42) && go(18, 4.5f, 45) && go(20, 4.5f, 46) &&
                         turn(0) && go(21.2f, 4.5f, 45) && go(23.2f, 4.5f, 45, true) && go(28, 4.5f, 45) &&
                         go(33.2f, 4.5f, 45) && go(35.2f, 4.5f, 45, true) && go(37, 4.5f, 45) &&
                         go(37, 4.5f, 49) && go(42, 4.5f, 49) && go(42, 4.5f, 40) && climb(8) &&
                         go(44, 8.5f, 37) && go(44, 8.5f, 32) && go(44, 8.5f, 35) && go(48, 8.5f, 36) &&
                         turn(1) && go(49.2f, 8.5f, 35) && go(51.2f, 8.5f, 35, true) && go(56, 8.5f, 35) &&
                         go(61.2f, 8.5f, 35) && go(63.2f, 8.5f, 35, true) && go(64, 8.5f, 35) &&
                         go(64, 8.5f, 39) && go(67, 8.5f, 39) && go(67, 8.5f, 37) && climb(13) &&
                         go(67, 13.5f, 32) && go(69, 13.5f, 32);
              }));
}
