#include "../../Tests/InputTestPlayback.h"
// 録画ツールと探索ステージの接続。ゲームの通常ステージは変更しない。
#include "GameRuntime.h"
#include "CaptureEnvironment.h"
#include "GameClearScene.h"
#include "Goal.h"
#include "../Stage/RotationIsland.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#endif

// 探索霧の比較に使うステージ・カメラ・記録状態を準備する。
void GameRuntime::BeginFogTrial() {
    if (startIntro_) {
        startIntro_->Cancel(camera.get());
    }
    sceneFade_.Reset();
    startIntroPending_ = false;
    fogTrial_ = true;
    fogExplorer_.Reset();
    stageMap_.Initialize(48, 10, 64);
    stageMap_.SetClearColor({.48f, .64f, .76f, 1});
    stageMap_.SetLightColor({1, .96f, .90f});
    stageMap_.SetLightIntensity(.85f);
    stageMap_.SetWeatherPresetName("");
    // 広い出発点から細い道へ。左の分岐でシャボン玉を回収して奥の星へ進む。
    for (int z = 5; z <= 16; ++z) {
        for (int x = 14; x <= 30; ++x) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    for (int z = 16; z <= 56; ++z) {
        for (int x = 19; x <= 25; ++x) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    for (int z = 25; z <= 29; ++z) {
        for (int x = 8; x <= 19; ++x) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    for (int z = 22; z <= 32; ++z) {
        for (int x = 5; x <= 11; ++x) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    // 柱で距離の基準を作る。通路上は塞がず、スキャンで先の道が見える。
    for (int z = 18; z <= 54; z += 9) {
        for (int y = 1; y <= 3; ++y) {
            stageMap_.SetBlock(18, y, z, BlockType::Wall);
            stageMap_.SetBlock(26, y, z, BlockType::Wall);
        }
    }
    stageMap_.SetBlock(22, 1, 10, BlockType::PlayerStart);
    stageMap_.SetBlock(8, 1, 27, BlockType::BubblePickup);
    stageMap_.SetBlock(22, 1, 54, BlockType::Goal);
    backupMap_ = stageMap_;
    stageRenderer_->BuildFromStageMap(stageMap_);
    blenderStageActive_ = false;
    player_->SetExternalCollisionBoxes(nullptr);
    stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
    playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
    player_->SetStageCollisionEnabled(true);
    blockInventory_.Initialize(0);
    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    isGoalReached_ = isGoalBlocked_ = isGamePaused_ = false;
    useFirstPersonCamera_ = false;
    objectiveGuideActive_ = false;
    RefreshGoalGuideTarget();
    gameplayCameraController_.ConfigureExploration();
    sceneManager_->ChangeScene(SceneType::GamePlay, *this);
    weatherRuntimeController_.StopStorm(*particleManager);
    particleManager->SetWeatherEmitterActive(false);
    particleManager->SetAmbientCloudEmitterActive(false);
    particleManager->ClearParticles();
    fogUpdatedAt_ = std::chrono::steady_clock::now();
}

// プレイヤーの移動に合わせて、探索済みの範囲を霧へ反映する。
void GameRuntime::UpdateExplorationFog() {
    if (buildTrial_) {
        UpdateBuildTrial();
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - fogUpdatedAt_).count();
    fogUpdatedAt_ = now;
    const float captureDuration = CaptureEnvironment("CG2_SHOT") == "route" ? 12.0f : 10.0f;
    // クリア画面へ遷移しても撮影の終了処理を止めない。
    // キャンペーン撮影の長さはUpdateCaptureToolsで管理し、旧撮影の上限を重ねない。
    if (comparisonActive_ && comparisonRecordingStarted_ && CaptureEnvironment("CG2_CAMPAIGN_SHOT").empty() &&
        std::chrono::duration<float>(now - comparisonStarted_).count() >= captureDuration + 1.5f) {
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            PostQuitMessage(0);
        }
    }
    const bool active =
        fogTrial_ && (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace);
    if (!active) {
        object3dCommon->SetExplorationFog({0, 0, 0, 0}, {}, {}, {});
        return;
    }
    if (comparisonActive_) {
        // 実入力の録画とは別の再現撮影。カメラ・位置・時刻は全方式で同一。
        const float elapsed = std::chrono::duration<float>(now - comparisonStarted_).count();
        const float t = (std::max)(0.0f, elapsed - 1.5f);
        const auto shot = CaptureEnvironment("CG2_SHOT");
        float yaw = -.8f * std::sin(t * .7f), distance = 20, height = 14, pitch = .55f;
        Vector3 p{22, .5f, 10 + std::clamp(t, 0.0f, 8.0f) * 1.4f};
        if (shot == "footpath") {
            p = {22, .5f, 14 + std::clamp(t, 0.0f, 8.0f) * 1.5f};
            yaw = .25f;
            distance = 9;
            height = 6;
            pitch = .56f;
        }
        if (shot == "branch") {
            p = {22, .5f, 27};
            yaw = -.8f * std::sin(t * .65f);
            distance = 15;
            height = 10;
            pitch = .56f;
        }
        if (shot == "character") {
            p = {22, .5f, 10};
            yaw = t * .63f;
            distance = 3.8f;
            height = 1.65f;
            pitch = .22f;
            player_->SetRotation({0, 3.14159265f, 0});
        }
        if (shot == "route") {
            // 未回収の星、分岐の回収アイテム、回収後の星を順に確認する再現配置。
            p = t < 3 ? Vector3{22, .5f, 54} : t < 6 ? Vector3{8, .5f, 27} : Vector3{22, .5f, 54};
            yaw = .25f;
            distance = 12;
            height = 8;
            pitch = .54f;
        }
        player_->SetPosition(p);
        camera->SetPosition({p.x - std::sin(yaw) * distance, p.y + height, p.z - std::cos(yaw) * distance});
        camera->SetRotation({pitch, yaw, 0});
        camera->SetFov(.9f);
        camera->Update();
        if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
            FrameRecorder::Options options;
            options.name = comparisonMode_ == 0 ? "baseline" : comparisonMode_ == 1 ? "bubble" : "scan";
            if (!shot.empty()) {
                options.name = shot + "-" + options.name;
            }
            const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
            if (!output.empty()) {
                options.directory = output;
            }
            options.gifSeconds = static_cast<int>(captureDuration);
            if (!dxCommon->Recorder().Start(options)) {
                PostQuitMessage(2);
                return;
            }
            comparisonRecordingStarted_ = true;
        }
        if (t >= 1.2f && !comparisonScanned_ && shot != "character") {
            fogExplorer_.TryScan();
            comparisonScanned_ = true;
        }
        if (elapsed >= captureDuration + 1.5f && comparisonRecordingStarted_ && dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (elapsed >= captureDuration + 1.5f && comparisonRecordingStarted_ && !dxCommon->Recorder().IsBusy()) {
            PostQuitMessage(0);
        }
    }
    const bool paused = (gameOver_ && gameOver_->IsActive()) || (startIntro_ && startIntro_->BlocksInput()) ||
                        isGamePaused_ || (blockInventoryUI_ && blockInventoryUI_->IsActive()) ||
                        sceneFade_.CurrentPhase() != SceneFadePhase::None || isGoalReached_ ||
                        (!comparisonActive_ && IsWindowInactive());
    if (!paused && input->TriggerKey(DIK_G)) {
        fogExplorer_.TryScan();
    }
    fogExplorer_.Update(dt, player_->GetPosition(), camera->GetRotation().y, paused);
    const auto p = fogExplorer_.Origin(), d = fogExplorer_.Direction();
    object3dCommon->SetExplorationFog({1, 4, 28, .94f}, {p.x, p.y, p.z, static_cast<float>(fogExplorer_.Mode())},
                                      {d.x, 0, d.z, 28}, {fogExplorer_.Strength(), fogExplorer_.Radius(), 0, 0});
    scanMeter_->SetSize({280 * (1 - fogExplorer_.Cooldown() / 6), 7});
    scanMeter_->Update();
}

// 録画や比較に必要な案内・計測表示を画面へ重ねる。
void GameRuntime::DrawCaptureOverlay() {
    if (dioramaCapture_) {
        return;
    }
    spriteCommon->PreDraw();
    if (buildTrial_ && (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace)) {
        buildLabels_[buildStatus_]->Draw();
        buildCounts_[blockInventory_.GetBlockCount(BlockType::Wall, 1) > 0 ? 1 : 0]->Draw();
        return;
    }
    const auto shot = CaptureEnvironment("CG2_SHOT");
    if (fogTrial_ && currentMode_ == AppMode::GamePlay && shot != "character" && shot != "route") {
        fogLabels_[fogExplorer_.Mode()]->Draw();
        scanMeter_->Draw();
    }
    if (dxCommon->Recorder().IsRecording()) {
        fogLabels_[4]->Draw();
    }
}
