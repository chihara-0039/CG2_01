#pragma once
#include "../Engine/Utility/CameraControlFlow.h"
#include "../Engine/Graphics/Particle/ParticleMotion.h"
#include "../Game/Stage/StageMap.h"
#include <cassert>
#include <cmath>
#include <iostream>

// 初期値だけでなく、編集した設定が状態・地形・粒子の実処理へ届くことを検証する。
inline void VerifyTuningConsumers() {
    Engine::CameraControlFlow flow;
    Engine::CameraControlPose pose{{}, {}, 10};
    Engine::CameraControlInput input;
    input.middle = true;
    input.mouseX = 10;
    input.tuning.mouseOrbit = .01f;
    flow.Update(pose, input);
    assert(std::abs(pose.rotation.y + .1f) < .00001f);

    StageMap map, unchanged;
    map.Initialize(4, 4, 4);
    unchanged.Initialize(4, 4, 4);
    map.SetBlock(1, 1, 1, BlockType::CrumblingFloor);
    unchanged.SetBlock(1, 1, 1, BlockType::CrumblingFloor);
    StageCellTuning cells;
    cells.crumbleSeconds = .25f;
    cells.respawnSeconds = .5f;
    map.ApplyCellTuning(cells);
    map.StartCrumbling({1, 1, 1});
    unchanged.StartCrumbling({1, 1, 1});
    map.Update(.3f, {});
    unchanged.Update(.3f, {});
    assert(map.GetCell(1, 1, 1)->isHidden && !unchanged.GetCell(1, 1, 1)->isHidden);
    map.Update(.3f, {});
    assert(!map.GetCell(1, 1, 1)->isHidden);

    Engine::Particle p{};
    p.type = Engine::Particle::Type::Debris;
    p.maxTime = 1;
    p.lifeTime = .5f;
    p.baseScale = {1, 1, 1};
    Engine::ParticleMotionTuning motion;
    motion.debrisGravity = 8;
    Engine::SelectParticleMotion(p).Update(p, 0, motion);
    assert(p.transform.translate.y == -2);
    motion.debrisGravity = 0;
    Engine::SelectParticleMotion(p).Update(p, 0, motion);
    assert(p.transform.translate.y == 0);
    std::cout << "PASS: edited camera, independent cell timing and particle trajectories reach real behavior\n";
}
