#pragma once
#include "Object3d.h"
#include "Model.h"
#include "Player.h"
#include "Camera.h"
#include "Sound.h"
#include "StageMap.h"
#include "ParticleManager.h"
#include "StarGetTimeline.h"
#include <chrono>
#include <memory>

// 取得用の星・カメラ・モーション・効果音を、通常プレイの状態から分離する。
class StarGetPresentation {
  public:
    void Begin(Engine::Object3dCommon *common, Player &player, const Engine::Camera &camera, const StageMap &map,
               const Engine::Vector3 &source);
    float DeltaTime();
    void Update(float time, Player &player, Engine::Camera &camera, const StageMap &map,
                Engine::ParticleManager *particles, const Engine::Matrix4x4 &lightVP, bool moveCamera);
    void Draw(const Engine::Camera &camera, const Engine::Matrix4x4 &lightVP);
    void Cancel(Player *player);
    void Finalize();
    bool Active() const { return active_; }
    Engine::Vector3 LightPosition() const { return starPosition_; }

  private:
    std::unique_ptr<Engine::Model> model_;
    std::unique_ptr<Engine::Object3d> object_;
    Engine::Sound sound_;
    Engine::Sound::SoundData chime_{};
    static Engine::Sound::SoundData MakeChime();
    static float ClearFraction(const StageMap &map, const Engine::Vector3 &target, const Engine::Vector3 &offset);
    Engine::Vector3 foot_{}, rotation_{}, source_{}, cameraStart_{}, cameraRotation_{}, starPosition_{};
    float yaw_ = 0, startFov_ = 0, previous_ = 0;
    bool active_ = false, soundReady_ = false, customAnimation_ = false, testAnimation_ = false;
    int motion_ = -1;
    std::chrono::steady_clock::time_point last_{};
};
