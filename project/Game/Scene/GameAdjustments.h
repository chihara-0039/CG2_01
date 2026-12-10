#pragma once
#include "../../Engine/Utility/AdjustmentStore.h"
#include <optional>
#include "../../Engine/Utility/EditorCameraTuning.h"
#include "../../Engine/Graphics/Particle/ParticleMotionTuning.h"
#include "../../Engine/Graphics/Particle/ParticleEmissionTuning.h"
#include "../Player/PlayerTuning.h"
#include "../Camera/CameraControlTuning.h"
#include "../Camera/GameplayCameraPresets.h"
#include "../Stage/IslandTurnTuning.h"
#include "../Stage/StageCellTuning.h"
#include "../../Engine/Graphics/Particle/ParticleAppearanceCatalog.h"

// 設定値を型付きスナップショットへ変換し、実行中の各機能へ渡す。
class GameAdjustments {
  public:
    static constexpr const char *kFile = "Resources/Settings/gameplay_tuning.json";
    GameAdjustments();
    GameAdjustments(const GameAdjustments &) = delete;
    GameAdjustments &operator=(const GameAdjustments &) = delete;
    bool Load(const std::filesystem::path &path = kFile);
    bool Save(const std::filesystem::path &path = kFile);
    bool ReloadIfChanged();
    bool Set(size_t index, double value);
    void Reset();
    const Engine::AdjustmentStore &Store() const { return store_; }
    const Engine::ParticleEmissionTuning &ParticleEmission() const { return particleEmission_; }
    const Engine::ParticleMotionTuning &ParticleMotion() const { return particleMotion_; }
    const PlayerTuning &Player() const { return player_; }
    const CameraControlTuning &Camera() const { return camera_; }
    const Engine::EditorCameraTuning &EditorCamera() const { return editorCamera_; }
    const auto &CameraPresets() const { return cameraPresets_; }
    const auto &DefaultCamera() const { return defaultCamera_; }
    const StageCellTuning &StageCells() const { return stageCells_; }
    const IslandTurnTuning &Rotation() const { return rotation_; }
    const Engine::ParticleAppearance::Settings &Particles() const { return particles_; }

  private:
    void Bind(const char *group, const char *key, const char *label, const char *unit, float &target,
              float minimum, float maximum, bool integer = false);
    void BindColor(const std::string &group, const char *prefix, Engine::Vector4 &color);
    void Sync();
    void ObserveFile(const std::filesystem::path &path);
    std::filesystem::path observedPath_;
    std::optional<std::filesystem::file_time_type> observedWrite_;
    std::optional<uintmax_t> observedBytes_;
    Engine::AdjustmentStore store_;
    PlayerTuning player_;
    Engine::ParticleMotionTuning particleMotion_;
    Engine::ParticleEmissionTuning particleEmission_;
    CameraControlTuning camera_;
    Engine::EditorCameraTuning editorCamera_;
    IslandTurnTuning rotation_;
    StageCellTuning stageCells_;
    std::array<GameplayCameraPresets::Preset, GameplayCameraPresets::kCatalog.size()> cameraPresets_ =
        GameplayCameraPresets::kCatalog;
    GameplayCameraPresets::Preset defaultCamera_ = GameplayCameraPresets::kDefault;
    Engine::ParticleAppearance::Settings particles_;
    std::vector<float *> targets_;
};
