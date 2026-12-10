#pragma once
#include "Input.h"
#include "Camera.h"
#include "WinApp.h"
#include "Player.h"
#include "StageMap.h"
#include "GameplayCameraPresets.h"
#include "CameraControlTuning.h"

/// <summary>
/// ゲームプレイ中のカメラ操作を管理するコントローラークラス。
/// マウス移動・画面端クリックやキー入力に応じて極座標（角度・ピッチ）を計算し、
/// カメラの位置と回転を自動計算・反映します。
/// </summary>
class GameplayCameraController {
  public:
    /// <summary>
    /// カメラの角度とピッチの初期化を行います。
    /// </summary>
    void Initialize();
    // 開始画角は次のResetCameraから、操作感度は次フレームから使う。
    void ApplyTuning(const CameraControlTuning &controls,
                     const std::array<GameplayCameraPresets::Preset, GameplayCameraPresets::kCatalog.size()> &presets,
                     const GameplayCameraPresets::Preset &fallback) {
        controls_ = controls;
        presets_ = presets;
        fallback_ = fallback;
        cameraDirty_ = true;
    }
    void ReapplyPreset(Engine::Camera *camera, Player *player, const StageMap &map) {
        ResetCamera(camera, player, map, currentStageIndex_);
    }
    // 箱庭を見回しやすいカメラの距離・角度・注視点を設定する。
    void ConfigureDiorama() {
        cameraDistance_ = 25;
        cameraHeight_ = 25;
        cameraPitch_ = .65f;
        cameraAngle_ = -.65f;
        cameraFov_ = .80f;
        referenceFov_ = .80f;
        cameraPivot_ = {7.5f, 2.5f, 7.5f};
        followPlayerMode_ = false;
        currentStageIndex_ = 6;
        cameraDirty_ = true;
    }
    // 箱庭の撮影に使う、固定の構図と追従設定を適用する。
    void ConfigureDioramaShot(const Engine::Vector3 &pivot, float yaw, float pitch, float distance) {
        ConfigureDiorama();
        cameraPivot_ = pivot;
        cameraAngle_ = yaw;
        cameraPitch_ = pitch;
        cameraDistance_ = distance;
        cameraHeight_ = distance;
    }
    // 探索ステージ用の近い追従視点。既存ステージのプリセットは変更しない。
    void ConfigureExploration() {
        cameraDistance_ = 24;
        cameraHeight_ = 22;
        cameraPitch_ = .62f;
        cameraAngle_ = 0;
        cameraFov_ = .9f;
        referenceFov_ = .9f;
        followPlayerMode_ = true;
        currentStageIndex_ = 1;
        cameraDirty_ = true;
    }

    /// <summary>
    /// 毎フレームの入力情報からカメラ位置を計算・更新します。
    /// </summary>
    /// <param name="input">入力管理オブジェクト</param>
    /// <param name="camera">操作対象のカメラ</param>
    /// <param name="winApp">ウィンドウ管理オブジェクト</param>
    void Update(Engine::Input *input, Engine::Camera *camera, Engine::WinApp *winApp, Player *player,
                bool placementMode = false);

    /// <summary>
    /// 現在のカメラ横回転角度（ラジアン）を取得します。
    /// </summary>
    float GetAngle() const { return cameraAngle_; }
    void ForceUpdate() { cameraDirty_ = true; }

    /// <summary>
    /// 現在のカメラ縦見下ろし角度（ピッチ・ラジアン）を取得します。
    /// </summary>
    float GetPitch() const { return cameraPitch_; }

    /// <summary>
    /// 現在のカメラFOVを取得します。
    /// </summary>
    float GetFov() const { return cameraFov_; }

    /// <summary>
    /// カメラFOVを強制的に設定します（ImGuiデバッグ用）。
    /// </summary>
    void SetFov(float fov) { cameraFov_ = fov; }

    /// <summary>
    /// カメラの横回転角度を強制的に設定します。
    /// </summary>
    void SetAngle(float angle) { cameraAngle_ = angle; }

    /// <summary>
    /// カメラの縦見下ろし角度（ピッチ）を強制的に設定します。
    /// </summary>
    void SetPitch(float pitch) { cameraPitch_ = pitch; }

    void SetFollowPlayerMode(bool follow) {
        followPlayerMode_ = follow;
        cameraDirty_ = true;
    }
    // プレイヤー追従とステージ俯瞰を切り替え、注視点を調整する。
    void TogglePlayerFollow(Player *player) {
        SetFollowPlayerMode(!followPlayerMode_);
        if (followPlayerMode_ && player) {
            auto pivot = player->GetPosition();
            pivot.y += .8f;
            SetCameraPivot(pivot);
        }
    }

    bool IsFollowPlayerMode() const { return followPlayerMode_; }
    void SetCameraPivot(const Engine::Vector3 &pivot) {
        cameraPivot_ = pivot;
        cameraDirty_ = true;
    }

    /// <summary>
    /// カメラ位置と角度をデフォルト状態にリセットし、即座に反映します。
    /// </summary>
    void ResetCamera(Engine::Camera *camera, Player *player, const StageMap &stageMap, int stageIndex);

    bool IsWallTransparencyEnabled() const { return enableWallTransparency_; }

    float GetWallTransparencyAlpha() const { return wallTransparencyAlpha_; }

  private:
    void ApplyCamera(Engine::Camera *camera);
    Engine::Vector2 ZoomRange() const;
    void AddZoom(Engine::Camera *camera, float delta);

  private:
    CameraControlTuning controls_;
    std::array<GameplayCameraPresets::Preset, GameplayCameraPresets::kCatalog.size()> presets_ =
        GameplayCameraPresets::kCatalog;
    GameplayCameraPresets::Preset fallback_ = GameplayCameraPresets::kDefault;
    // カメラの極座標パラメータ
    float cameraAngle_ = 0.0f;  // 水平方向の回転角度
    float cameraPitch_ = 0.75f; // 垂直方向の見下ろし角度

    //ズーム制限
    float minDistance_ = 18.0f;
    float maxDistance_ = 45.0f;

    //高さ倍率
    float heightRate_ = 0.55f;

    float cameraFov_ = 0.55f;
    float referenceFov_ = 0.55f; // ステージ初期画角。ズーム時の実移動の基準。
    float minFov_ = 0.25f;
    float maxFov_ = 1.0f;

    Engine::Vector3 cameraPivot_ = {4.0f, 9.0f, 4.5f};
    float cameraDistance_ = 35.0f;
    float cameraHeight_ = 20.0f;

    bool cameraDirty_ = true;

    float initialPivotYOffset_ = 8.0f;
    bool followPlayerMode_ = true;


    //透過させるか
    bool enableWallTransparency_ = true;

    //透過の強さ
    float wallTransparencyAlpha_ = 0.25f;

  private:
    int currentStageIndex_ = 0;
};
