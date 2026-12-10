#pragma once

// 街区・列柱神殿・書庫を回し、配置なしの連続移動で8個の鍵と星へ到達する。
inline void VerifyKingdomPlayerPhysics(const auto &trial, const auto &tick, const auto &move) {
    trial("clockwork kingdom continuous eight-key route through three massive islands",
          [&](StageMap &map, Player &player, Engine::Input &input) {
              if (!map.LoadFromFile("Resources/Stages/rotationKingdom.txt") || map.GetRotationRegions().size() != 3) {
                  return false;
              }
              player.SetRespawnPosition({10, 4.5f, 86});
              player.Respawn();
              for (int frame = 0; frame < 4; ++frame) {
                  tick(map, player, input, 0, 0, {});
              }
              const auto go = [&](float x, float y, float z, bool jump = false) {
                  return move(map, player, input, Engine::Vector3{x, y, z}, jump);
              };
              const auto turn = [&](int index) {
                  return RotationIsland::NearestControl(map, player.GetPosition()) == index &&
                         RotationIsland::Apply(map, player.GetPosition(), false, map.GetRotationRegions()[index]);
              };
              const auto climb = [&](float top) {
                  for (int frame = 0; frame < 200; ++frame) {
                      if (!tick(map, player, input, 0, -.95f, {})) {
                          return false;
                      }
                      if (player.GetPosition().y > top + .4f && !player.IsOnLadder()) {
                          return true;
                      }
                  }
                  return false;
              };
              return go(12, 4.5f, 86) && go(12, 4.5f, 96) && go(12, 4.5f, 86) && go(21, 4.5f, 88) &&
                     turn(0) && go(22.2f, 4.5f, 86) && go(24.2f, 4.5f, 86, true) && go(31, 4.5f, 86) &&
                     go(40, 4.5f, 86) && go(49, 4.5f, 86) && go(56.2f, 4.5f, 86) &&
                     go(58.2f, 4.5f, 86, true) && go(66, 4.5f, 86) && go(66, 4.5f, 79) && climb(8) &&
                     go(69, 8.5f, 70) && go(73, 8.5f, 67) && turn(1) && go(71, 8.5f, 64.2f) &&
                     go(71, 8.5f, 61.8f, true) && go(71, 8.5f, 50) && go(71, 8.5f, 38.2f) &&
                     go(71, 8.5f, 35.8f, true) && go(77, 8.5f, 29) && go(81, 8.5f, 34) && turn(2) &&
                     go(83.2f, 8.5f, 32) && go(85.2f, 8.5f, 32, true) && go(95, 8.5f, 32) &&
                     go(105.2f, 8.5f, 32) && go(107.2f, 8.5f, 32, true) && go(110, 8.5f, 32) &&
                     go(110, 8.5f, 38) && go(117, 8.5f, 38) && go(117, 8.5f, 36) && climb(14) &&
                     go(117, 14.5f, 30) && go(114, 14.5f, 30) && go(120, 14.5f, 30) &&
                     player.GetCollectedLevelKeys() == 8;
          });
}
