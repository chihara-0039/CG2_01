#pragma once
#include "Camera.h"
#include "Sprite.h"
#include "Sound.h"
#include "Input.h"
#include "GameOverTimeline.h"
#include <array>
#include <chrono>
#include <memory>
namespace Engine {
class ParticleManager;
}

// 通常ゲーム専用。死亡地点を保存して物理から分離し、選択待ちと再開幕まで管理する。
class GameOver {
  public:
    using Action = GameOverTimeline::Action;
    void Initialize(Engine::SpriteCommon *common, const std::array<uint32_t, 9> &textures);
    void Begin(Engine::Camera *camera, const Engine::Vector3 &position, const Engine::Vector3 &rotation, bool fall,
               float fallVelocity = -6.0f);
    Action Update(Engine::Camera *camera, const Engine::Input &input, bool visible,
                  Engine::ParticleManager *particles = nullptr);
    void Draw();
    void Cancel(Engine::Camera *camera);
    void Finalize();
    bool IsActive() const { return flow_.Active(); }
    bool IsShowingFailure() const { return flow_.Active() && !flow_.Revealing(); }
    const Engine::Vector3 &GetPosition() const { return position_; }
    const Engine::Vector3 &GetRotation() const { return rotation_; }
    float GetPlayerScale() const { return playerScale_; }

  private:
    void UpdateSprites();
    Engine::Sound::SoundData MakeSound(int kind);
    // 8pxの水平帯で円の外側だけを覆う。円形の穴を滑らかに閉じる。
    std::array<std::unique_ptr<Engine::Sprite>, 180> iris_;
    std::array<std::unique_ptr<Engine::Sprite>, 5> labels_;
    std::array<std::unique_ptr<Engine::Sprite>, 8> letters_;
    std::array<std::unique_ptr<Engine::Sprite>, 24> sparks_;
    std::unique_ptr<Engine::Sprite> backdrop_, sigil_;
    std::unique_ptr<Engine::Sprite> flash_;
    std::unique_ptr<Engine::Sprite> selection_;
    Engine::Sound sound_;
    Engine::Sound::SoundData failureSound_{}, titleSound_{}, cursorSound_{}, confirmSound_{};
    std::chrono::steady_clock::time_point lastUpdate_{};
    Engine::Vector3 initialPosition_{}, initialRotation_{}, position_{}, rotation_{};
    Engine::Vector3 cameraPosition_{}, cameraRotation_{};
    float cameraFov_ = .55f;
    GameOverTimeline::Flow flow_;
    GameOverTimeline::Frame frame_{};
    bool fall_ = false, titleSoundPlayed_ = false;
    float selectionY_ = 425;
    float playerScale_ = 1;
    float trailTimer_ = 0;
    float fallVelocity_ = -6.0f;
};
