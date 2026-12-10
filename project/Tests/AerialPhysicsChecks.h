#pragma once

// 実際のPlayerと入力を使い、四方の壁・薄い床・再挑戦を検証する。
template<class Trial, class Tick>
// 入力をフレーム単位で進め、描画オブジェクトなしで本体の当たり判定を使う。
void VerifyAerialPhysics(Trial &trial, Tick &tick) {
    const auto setup = [&](StageMap &map, Player &p, Engine::Input &in) {
        map.Initialize(16, 16, 16);
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                map.SetBlock(x, 0, z, BlockType::Ground);
            }
        }
        p.SetRespawnPosition({8, .5f, 8});
        p.Respawn();
        tick(map, p, in, 0, 0, {});
    };
    for (const auto direction : {Engine::Vector3{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}}) {
        const std::string label = "wall kick rebounds away from wall " + std::to_string(direction.x) + "," + std::to_string(direction.z);
        trial(label.c_str(), [&](StageMap &map, Player &p, Engine::Input &in) {
            setup(map, p, in);
            for (int y = 1; y < 8; ++y) {
                map.SetBlock(8 + static_cast<int>(direction.x), y, 8 + static_cast<int>(direction.z), BlockType::Wall);
            }
            p.SetPosition({8 + direction.x * .10f, 3, 8 + direction.z * .10f});
            for (int f = 0; f < 7; ++f) {
                tick(map, p, in, 0, 0, {});
            }
            const auto before = p.GetPosition();
            tick(map, p, in, 0, 0, {DIK_SPACE});
            const auto after = p.GetPosition();
            const float away = (before.x - after.x) * direction.x + (before.z - after.z) * direction.z;
            return after.y > before.y + .2f && away > .15f && std::string_view(p.GetActionName()) == "WallJump";
        });
    }
    trial("air jump without a wall is refused", [&](StageMap &map, Player &p, Engine::Input &in) {
        setup(map, p, in);
        p.SetPosition({8, 5, 8});
        for (int f = 0; f < 7; ++f) {
            tick(map, p, in, 0, 0, {});
        }
        const float before = p.GetPosition().y;
        tick(map, p, in, 0, 0, {DIK_SPACE});
        return p.GetPosition().y < before && std::string_view(p.GetActionName()) != "WallJump";
    });
    trial("ground pound is ignored on the ground", [&](StageMap &map, Player &p, Engine::Input &in) {
        setup(map, p, in);
        tick(map, p, in, 0, 0, {DIK_LCONTROL});
        return p.IsGrounded() && !p.ConsumePoundLanding();
    });
    trial("ground pound descends immediately and lands on one cell floor",
          [&](StageMap &map, Player &p, Engine::Input &in) {
              setup(map, p, in);
              p.SetPosition({8, 10, 8});
              tick(map, p, in, 0, 0, {});
              const float before = p.GetPosition().y;
              tick(map, p, in, 0, 0, {DIK_LCONTROL});
              if (p.GetPosition().y > before - .35f || std::string_view(p.GetActionName()) != "GroundPound") {
                  return false;
              }
              for (int f = 0; f < 40 && !p.IsGrounded(); ++f) {
                  tick(map, p, in, 0, 0, {DIK_X});
              }
              const float y = p.GetPosition().y;
              return p.IsGrounded() && y >= .5f && y < .57f && p.ConsumePoundLanding() && !p.ConsumePoundLanding();
          });
    trial("retry cancels ground pound and its pending impact", [&](StageMap &map, Player &p, Engine::Input &in) {
        setup(map, p, in);
        p.SetPosition({8, 8, 8});
        tick(map, p, in, 0, 0, {});
        tick(map, p, in, 0, 0, {DIK_LCONTROL});
        p.Respawn();
        tick(map, p, in, 0, 0, {});
        tick(map, p, in, 0, 0, {DIK_SPACE});
        return p.GetPosition().y > .65f && !p.ConsumePoundLanding();
    });
}
