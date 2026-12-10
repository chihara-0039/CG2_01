#pragma once

#include "BaseScene.h"
#include "Camera.h"
#include "Model.h"
#include "Object3d.h"
#include "Sound.h"
#include "JournalResultTimeline.h"
#include "ParticleManager.h"
#include <array>
#include <chrono>

#include <memory>
#include <string>
#include <vector>

// ゴール取得後に手帳へ打刻し、完了後は表紙も見返せるクリアシーン。
class GameClearScene final : public BaseScene {
  public:
    void Initialize(GameRuntime &game) override;
    void Update(GameRuntime &game, const SceneUpdateContext &context) override;
    void Draw(GameRuntime &game) override;
    void Finalize(GameRuntime &game) override;
    static void HandleNavigation(GameRuntime &game, bool stampFinished);

  private:
    enum Part {
        Back,
        Pages,
        Paper,
        Cover,
        CoverArt,
        Inside,
        Ink,
        Shadow,
        Stamp,
        Count
    };
    std::array<std::unique_ptr<Engine::Model>, Count> models_;
    std::array<std::unique_ptr<Engine::Object3d>, Count> objects_;
    Engine::Camera camera_;
    // 本の専用カメラと深度で描き、背景花火とは独立して更新する。
    std::unique_ptr<Engine::ParticleManager> stampParticles_;
    Engine::Sound sound_;
    Engine::Sound::SoundData pageSound_{}, stampSound_{};
    static Engine::Sound::SoundData MakeSound(bool stamp);
    std::chrono::steady_clock::time_point lastUpdate_{};
    float elapsed_ = 0;
    JournalResult::Frame frame_{};
    JournalResult::Inspection inspection_{};
};
