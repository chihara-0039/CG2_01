#pragma once
#include "../Camera/GameplayCameraPresets.h"
#include "Object3d.h"
#include "Object3dCommon.h"
#include "Model.h"
#include "Camera.h"
#include "Input.h"
#include <vector>
#include <string>
#include <memory>
#include <array>

// ステージ選択画面の入力、選択中ステージ表示、決定状態を管理する。
class StageSelect {
  public:
    // ステージ一覧とプレビュー表示用オブジェクトを初期化する。
    void Initialize(Engine::Object3dCommon *objCommon, Engine::Input *input, int startIndex = 0,
                    bool loadPreview = true);

    // 入力に応じて選択ステージとプレビュー回転を更新する。
    void Update();

    // 選択中ステージのプレビューを描画する。
    void Draw();

    bool IsFnished() const { return isFinished_; }
    void ReportLoadFailure() {
        isFinished_ = false;
        loadFailed_ = true;
    }
    int GetSelectedIndex() const { return selectedStageIndex_; }
    // Presentation presets follow the level, even when the selection order changes.
    int GetSelectedCameraPresetIndex() const {
        return GameplayCameraPresets::ForCourse(GetSelectedFileName(), 0);
    }

    // 決定済みステージのファイル名を返す。呼び出し側はIsFnished後の使用を想定する。
    std::string GetSelectedFileName() const { return stageFiles_[selectedStageIndex_]; }
    bool HasLoadFailed() const { return loadFailed_; }
    float GetPreviewAngle() const { return previewAngle_; }
    int GetStageCount() const { return static_cast<int>(stageFiles_.size()); }

  private:
    Engine::Object3dCommon *object3dCommon_ = nullptr;
    Engine::Input *input_ = nullptr;
    Engine::Camera camera_;

    // 選択可能なステージファイル名の一覧。
    std::vector<std::string> stageFiles_;

    int selectedStageIndex_ = 0;
    bool isFinished_ = false;
    bool loadFailed_ = false;

    std::vector<std::unique_ptr<Engine::Model>> previewModels_;
    std::unique_ptr<Engine::Object3d> previewObject_;
    std::unique_ptr<Engine::Model> skyCloudModel_;
    std::vector<std::unique_ptr<Engine::Object3d>> skyClouds_;
    Engine::Camera previewCamera_;
    float previewAngle_ = 0.0f, previewPitch_ = 0.0f;
};
