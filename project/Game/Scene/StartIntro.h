#pragma once
#include "Sprite.h"
#include "Object3d.h"
#include "Model.h"
#include "Sound.h"
#include "Camera.h"
#include "StageFlyover.h"
#include <array>
#include <memory>
#include <chrono>

// ステージ到着専用。降下・追従視点・雲抜け・着地音を一つの時計で同期する。
class StartIntro {
  public:
    void Initialize(Engine::SpriteCommon *common, uint32_t cloudTexture, uint32_t starTexture,
                    Engine::Object3dCommon *objectCommon);
    void Begin(Engine::Camera *camera, const Engine::Vector3 &stageCenter, float stageRadius,
               const Engine::Vector3 &spawnPosition, const Engine::Vector3 &spawnRotation);
    void Update(Engine::Camera *camera, bool visible);
    void Cancel(Engine::Camera *camera);
    void Finalize();
    void Draw();
    void DrawLaunchCloud(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &projection,
                         const Engine::Matrix4x4 &lightVP);
    bool IsActive() const { return active_; }
    bool IsTouring() const { return active_; }
    bool IsPlayerVisible() const { return !active_ || frame_.playerVisible; }
    bool BlocksInput() const { return active_ && !frame_.landed; }
    const Engine::Vector3 &GetPlayerPosition() const { return frame_.playerPosition; }
    const Engine::Vector3 &GetPlayerRotation() const { return frame_.playerRotation; }
    const Engine::Vector3 &GetSpawnRotation() const { return spawnRotation_; }
    // 0:発生なし、1:小さな航跡雲、2:最初の雲塊。見えている時間だけ発生する。
    int ConsumeFlightCloud();
    const Engine::Vector3 &GetSpawnPosition() const { return spawn_; }
    bool ConsumeGo();

  private:
    void UpdateSprites();
    Engine::Sound::SoundData MakeTone(bool landing);
    std::unique_ptr<Engine::Model> launchCloudModel_;
    std::array<std::unique_ptr<Engine::Object3d>, 5> launchCloudObjects_;
    Engine::Vector3 launchCloudPosition_{};
    std::array<std::unique_ptr<Engine::Sprite>, 2> bars_;
    std::array<std::unique_ptr<Engine::Sprite>, 8> clouds_;
    std::array<std::unique_ptr<Engine::Sprite>, 24> trailStars_;
    Engine::Sound sound_;
    Engine::Sound::SoundData wind_{};
    Engine::Sound::SoundData landing_{};
    StageArrival::Frame frame_{};
    std::chrono::steady_clock::time_point lastUpdate_{};
    float elapsed_ = 0;
    float cameraFarClip_ = 100;
    Engine::Vector3 stageCenter_{};
    Engine::Vector3 spawn_{};
    Engine::Vector3 spawnRotation_{};
    float lastCloudAt_ = -1;
    float stageRadius_ = 3;
    StageFlyover::Pose gameCamera_{};
    bool active_ = false;
    bool windStarted_ = false;
    bool goPending_ = false;
};
