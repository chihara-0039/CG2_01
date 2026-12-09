#pragma once
#include "../../Engine/Utility/AdjustmentStore.h"
#include "../Player/PlayerTuning.h"
#include "../Camera/CameraControlTuning.h"
#include "../Camera/GameplayCameraPresets.h"
#include "../Stage/IslandTurnTuning.h"
#include "../../Engine/Graphics/Particle/ParticleAppearanceCatalog.h"

// 設定値を型付きスナップショットへ変換し、実行中の各機能へ渡す。
class GameAdjustments {
  public:
    static constexpr const char *File = "Resources/Settings/gameplay_tuning.json";
    GameAdjustments();
    GameAdjustments(const GameAdjustments &) = delete;
    GameAdjustments &operator=(const GameAdjustments &) = delete;
    bool Load(const std::filesystem::path &path = File);
    bool Save(const std::filesystem::path &path = File) { return store_.Save(path); }
    bool Set(size_t index, double value);
    void Reset();
    const AdjustmentStore &Store() const { return store_; }
    const PlayerTuning &Player() const { return player_; }
    const CameraControlTuning &Camera() const { return camera_; }
    const auto &CameraPresets() const { return cameraPresets_; }
    const auto &DefaultCamera() const { return defaultCamera_; }
    const IslandTurnTuning &Rotation() const { return rotation_; }
    const ParticleAppearance::Settings &Particles() const { return particles_; }

  private:
    void Bind(const char *group, const char *key, const char *label, const char *unit, float &target,
              float minimum, float maximum, bool integer = false);
    void BindColor(const std::string &group, const char *prefix, Vector4 &color);
    void Sync();
    AdjustmentStore store_;
    PlayerTuning player_;
    CameraControlTuning camera_;
    IslandTurnTuning rotation_;
    std::array<GameplayCameraPresets::Preset, GameplayCameraPresets::Catalog.size()> cameraPresets_ = GameplayCameraPresets::Catalog;
    GameplayCameraPresets::Preset defaultCamera_ = GameplayCameraPresets::Default;
    ParticleAppearance::Settings particles_;
    std::vector<float *> targets_;
};
