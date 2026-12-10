#pragma once

// 本編の地形とPlayerを使い、大跳びとダッシュの両方で谷を渡る。
template <class Tick>
// 途中で座標を変更せず、入力による踏み切りと対岸への着地を観測する。
bool CrossHarborGap(StageMap &map, Player &p, Engine::Input &in, Tick &tick, bool dash) {
    bool sawAction = false;
    for (int frame = 0; frame < 80; ++frame) {
        const bool ok = frame == 0
                            ? tick(map, p, in, 0, 0, dash ? std::initializer_list<BYTE>{DIK_D, DIK_SPACE}
                                                         : std::initializer_list<BYTE>{DIK_D, DIK_LSHIFT, DIK_SPACE})
                            : frame == 8 && dash ? tick(map, p, in, 0, 0, {DIK_D, DIK_X})
                                                 : tick(map, p, in, 0, 0, {DIK_D});
        sawAction = sawAction || std::string_view(p.GetActionName()) == (dash ? "AirDash" : "LongJump");
        if (!ok) {
            return false;
        }
        if (p.GetPosition().x > 40.2f && p.IsGrounded()) {
            return sawAction;
        }
    }
    return false;
}

// 梯子経由で最後の鍵へ進み、星まで連続して到達する。
template <class Tick, class Move>
// 谷越えから梯子・最後の鍵・星までを、同じPlayerで通過する。
bool FinishHarborRoute(StageMap &map, Player &p, Engine::Input &in, Tick &tick, Move &move) {
    if (!move(map, p, in, {29.2f, 1.5f, 12}, false) ||
        !move(map, p, in, {31.2f, 1.5f, 12}, true) ||
        !move(map, p, in, {35.2f, 1.5f, 12}, false) || !CrossHarborGap(map, p, in, tick, false) ||
        !move(map, p, in, {47, 1.5f, 9}, false)) {
        return false;
    }
    bool reachedTop = false;
    for (int frame = 0; frame < 180; ++frame) {
        if (!tick(map, p, in, 0, -.95f, {})) {
            return false;
        }
        if (p.GetPosition().y > 3.4f && !p.IsOnLadder()) {
            reachedTop = true;
            break;
        }
    }
    if (!reachedTop || !move(map, p, in, {45, 3.5f, 4}, false) || p.GetCollectedLevelKeys() != 3) {
        return false;
    }
    return move(map, p, in, {45, 1.5f, 12}, false);
}

// 各アクションと再挑戦を、完成コース上の独立した区間でも検証する。
template<class Trial, class Tick, class Move>
// 補助経路とアクション経路の両方を、完成コースの衝突判定で試す。
void VerifyHarborActions(Trial &trial, Tick &tick, Move &move) {
    const auto setup = [&](StageMap &map, Player &p, Engine::Input &in, const Engine::Vector3 &start) {
        if (!map.LoadFromFile("Resources/Stages/rotationHarbor.txt")) {
            return false;
        }
        p.SetRespawnPosition(start);
        p.Respawn();
        for (int frame = 0; frame < 4; ++frame) {
            tick(map, p, in, 0, 0, {});
        }
        return p.IsGrounded();
    };
    trial("harbor stepping stone reachable by normal jump", [&](StageMap &map, Player &p, Engine::Input &in) {
        return setup(map, p, in, {29.2f, 1.5f, 12}) && move(map, p, in, {31.2f, 1.5f, 12}, true);
    });
    for (bool dash : {false, true}) {
        trial(dash ? "harbor four-cell gap crossed by air dash" : "harbor four-cell gap crossed by long jump",
              [&](StageMap &map, Player &p, Engine::Input &in) {
                  return setup(map, p, in, {35.2f, 1.5f, 12}) && CrossHarborGap(map, p, in, tick, dash);
              });
    }
    trial("harbor lookout wall allows a wall kick", [&](StageMap &map, Player &p, Engine::Input &in) {
        if (!setup(map, p, in, {45, 1.5f, 6.9f})) {
            return false;
        }
        tick(map, p, in, 0, -.95f, {DIK_SPACE});
        for (int frame = 0; frame < 7; ++frame) {
            tick(map, p, in, 0, -.95f, {});
        }
        const auto before = p.GetPosition();
        tick(map, p, in, 0, -.95f, {DIK_SPACE});
        return std::string_view(p.GetActionName()) == "WallJump" && p.GetPosition().y > before.y + .2f &&
               p.GetPosition().z > before.z;
    });
    trial("harbor ground pound lands on lower island", [&](StageMap &map, Player &p, Engine::Input &in) {
        if (!setup(map, p, in, {45, 3.5f, 4})) {
            return false;
        }
        for (int frame = 0; frame < 80 && p.IsGrounded(); ++frame) {
            tick(map, p, in, 0, .95f, {});
        }
        tick(map, p, in, 0, .95f, {DIK_LCONTROL});
        const bool active = std::string_view(p.GetActionName()) == "GroundPound";
        for (int frame = 0; frame < 40 && !p.IsGrounded(); ++frame) {
            tick(map, p, in, 0, .95f, {});
        }
        return active && p.IsGrounded() && p.GetPosition().y > 1.49f && p.GetPosition().y < 1.6f &&
               p.ConsumePoundLanding();
    });
    trial("harbor checkpoint returns player to nearby runway", [&](StageMap &map, Player &p, Engine::Input &in) {
        if (!setup(map, p, in, {24, 1.5f, 12}) || !move(map, p, in, {25, 1.5f, 12}, false) ||
            !move(map, p, in, {29.2f, 1.5f, 12}, false)) {
            return false;
        }
        for (int frame = 0; frame < 90 && p.GetPosition().y > -2; ++frame) {
            tick(map, p, in, 0, .95f, {});
        }
        p.Respawn();
        tick(map, p, in, 0, 0, {});
        return std::abs(p.GetPosition().x - 25) < .6f && std::abs(p.GetPosition().z - 12) < .6f && p.IsGrounded();
    });
}
