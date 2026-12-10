#pragma once
#include "../Game/Stage/StageFootSurface.h"
#include "../Engine/Graphics/Particle/ParticleBillboard.h"
#include <cassert>

// 雨の落下軸と、床材・屋根による足元の表現を確認する。
inline void VerifyMovementWeather() {
    // 共通のTRS高速化は全ての軸回転・非等方拡縮・ゼロ拡縮でも従来の行列積と一致する。
    for (int i = 0; i < 512; ++i) {
        const Engine::Vector3 scale{(i % 7 - 3) * .4f, (i % 11 - 5) * .3f, (i % 13 - 6) * .2f};
        const Engine::Vector3 angles{i * .13f, i * -.07f, i * .031f}, position{12, -3, .75f};
        const auto rotation = Engine::Math::Multiply(Engine::Math::MakeRotateXMatrix(angles.x),
                                                     Engine::Math::Multiply(Engine::Math::MakeRotateYMatrix(angles.y),
                                                                            Engine::Math::MakeRotateZMatrix(angles.z)));
        const auto quaternion = Engine::Math::MakeQuaternionFromEuler(angles);
        for (int kind = 0; kind < 2; ++kind) {
            const auto direct = kind == 0 ? Engine::Math::MakeAffineMatrix(scale, angles, position)
                                          : Engine::Math::MakeAffineMatrix(scale, quaternion, position);
            const auto reference = Engine::Math::Multiply(
                Engine::Math::Multiply(Engine::Math::Matrix4x4MakeScaleMatrix(scale),
                                       kind == 0 ? rotation : Engine::Math::MakeRotateMatrix(quaternion)),
                Engine::Math::MakeTranslateMatrix(position));
            for (int row = 0; row < 4; ++row) {
                for (int column = 0; column < 4; ++column) {
                    assert(std::abs(direct.m[row][column] - reference.m[row][column]) < .00001f);
                }
            }
        }
    }
    const Engine::Vector3 velocity{.3f, -1, .2f};
    const auto expected = Engine::ParticleBillboard::Unit({-.3f, 1, -.2f});
    for (const auto &camera : {Engine::Vector3{0, 0, -10}, {10, 7, 2}, {-5, 20, 3}, Engine::Vector3{-.3f, 1, -.2f}}) {
        const auto basis = Engine::ParticleBillboard::AlongVelocity(velocity, {}, camera);
        // 高速な直接合成が、従来の行列積と同じ位置・向き・大きさになることを照合する。
        for (const float rotation : {0.f, .35f, 1.57f, -2.3f}) {
            const Engine::Vector3 scale{.12f, .8f, 1}, position{4, -3, 7};
            const auto direct = Engine::ParticleBillboard::World(scale, rotation, basis, position);
            const auto reference = Engine::Math::Multiply(
                Engine::Math::Matrix4x4MakeScaleMatrix(scale),
                Engine::Math::Multiply(Engine::Math::MakeRotateZMatrix(rotation),
                                       Engine::Math::Multiply(basis, Engine::Math::MakeTranslateMatrix(position))));
            for (int row = 0; row < 4; ++row) {
                for (int column = 0; column < 4; ++column) {
                    assert(std::abs(direct.m[row][column] - reference.m[row][column]) < .00001f);
                }
            }
        }
        assert(std::abs(basis.m[1][0] - expected.x) < .00001f);
        assert(std::abs(basis.m[1][1] - expected.y) < .00001f);
        assert(std::abs(basis.m[1][2] - expected.z) < .00001f);
        for (int axis = 0; axis < 3; ++axis) {
            float norm = 0, dot = 0;
            for (int k = 0; k < 3; ++k) {
                assert(std::isfinite(basis.m[axis][k]));
                norm += basis.m[axis][k] * basis.m[axis][k];
                dot += basis.m[axis][k] * basis.m[(axis + 1) % 3][k];
            }
            assert(std::abs(norm - 1) < .00001f && std::abs(dot) < .00001f);
        }
    }
    StageMap map;
    map.Initialize(8, 8, 8);
    map.SetBlock(3, 0, 3, BlockType::Ground);
    const Engine::Vector3 feet{3, .5f, 3};
    using StageFootSurface::Resolve;
    assert(Resolve(map, feet, false, false) == Engine::ContactSurface::Dirt);
    assert(Resolve(map, feet, true, false) == Engine::ContactSurface::Snow);
    assert(Resolve(map, feet, false, true) == Engine::ContactSurface::Wet);
    map.SetBlock(3, 4, 3, BlockType::Wall);
    assert(Resolve(map, feet, true, false) == Engine::ContactSurface::Dirt);
    assert(Resolve(map, feet, false, true) == Engine::ContactSurface::Dirt);
    map.SetBlock(3, 0, 3, BlockType::IceBlock);
    assert(Resolve(map, feet, true, true) == Engine::ContactSurface::Ice);
    map.SetBlock(3, 0, 3, BlockType::Wall, 107);
    assert(Resolve(map, feet, false, false) == Engine::ContactSurface::Stone);
}
