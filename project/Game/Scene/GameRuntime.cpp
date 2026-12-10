#include "../Stage/StageParticleCollisionWorld.h"
#include "MathConstants.h"
#include "../Stage/HarborActionGuide.h"
#include "EditorWorkspaceLayout.h"
#include <algorithm>
#include <cmath>
#include "GameRuntime.h"
#include "SceneEntryCatalog.h"
#include "CameraVisibility.h"
#include "EffectPresetStore.h"
#include "../Environment/WeatherPresetManager.h"

#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_win32.h"
#include "externals/imgui/imgui_impl_dx12.h"

// 入力と演出を進め、現在のシーン・カメラ・光源・UIを順に更新する。
void GameRuntime::Update() {
    UpdateExternalAdjustments();
    // フレーム間にGPUが失われても、UI読込やモデル更新へ進む前に停止する。
    dxCommon_->CheckGraphicsResult(dxCommon_->GetDevice()->GetDeviceRemovedReason(), "Begin game update");

    HandleModeChange();

    input_->Update();

    BeginFrameImGui();
    static const auto cloudClockStart = std::chrono::steady_clock::now();
    object3dCommon_->SetCloudTime(
        std::chrono::duration<float>(std::chrono::steady_clock::now() - cloudClockStart).count());
    UpdateCaptureTools();
    UpdateBlenderLevelFileWatch();
    if (input_->TriggerKey(DIK_F3)) {
        debugFlags_.showCollisionBoxes = !debugFlags_.showCollisionBoxes;
    }
    UpdateSceneFade();
    UpdateSceneTransition();

    bool isGuiCaptured = IsGuiCapturingMouse();

    Engine::Vector3 lightDir = UpdateLightCameraForFrame();
    const Engine::Matrix4x4 &lightVP = lightCamera_->GetViewProjectionMatrix();

    // 雷・ヒット発光の寿命は表示モードに関係なく毎フレーム減衰させる。
    // 以前はShowcase内だけで減衰していたため、通常ゲームでは次の雷まで残っていた。
    effectShowcaseController_.TickLight(Engine::SimulationTime::kFixedDeltaSeconds);

    UpdateHitEffectShortcut();

    // インベントリやポーズを開いている間は、カメラの距離・角度を変更しない。
    const bool gameplayUiBlocksCamera =
        (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace) &&
        (isGamePaused_ || (gameOver_ && gameOver_->IsActive()) || (startIntro_ && startIntro_->BlocksInput()) ||
         (blockInventoryUI_ && blockInventoryUI_->IsActive()) || (stageRenderer_ && stageRenderer_->IsTurning()));
    if (!gameplayUiBlocksCamera) {
        UpdateSharedCameraControls(isGuiCaptured);
    }

    camera_->Update();

    UpdateParticleDebugVisibility();

    // 調整欄での数値入力を、シーンの決定・移動・ジャンプへ同時に渡さない。
    bool adjustmentKeyboardActive = false;
#ifndef NDEBUG
    adjustmentKeyboardActive = showAdjustmentEditor_ && ImGui::GetIO().WantCaptureKeyboard;
#endif
    if (!adjustmentKeyboardActive) {
        UpdateCurrentMode(lightVP, isGuiCaptured);
    }

    UpdateExplorationFog();

    char expeditionShot[32]{};
    GetEnvironmentVariableA("CG2_CINEMATIC_SHOT", expeditionShot, sizeof(expeditionShot));
    if (std::string(expeditionShot) == "expedition") {
        camera_->SetPosition({20, 38, -20});
        camera_->SetRotation({.72f, 0, 0});
        camera_->SetFov(.82f);
        camera_->Update();
    }

    const bool usesNativeStage =
        !blenderStageActive_ && (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace ||
                                 currentMode_ == AppMode::StageEditor);
    if (usesNativeStage) {
        Engine::Vector3 minimum{-0.5f, -0.5f, -0.5f};
        Engine::Vector3 maximum{stageMap_.GetWidth() - 0.5f, stageMap_.GetHeight() - 0.5f, stageMap_.GetDepth() - 0.5f};
        if (player_) {
            const auto p = player_->GetPosition();
            minimum = {(std::min)(minimum.x, p.x - 2), (std::min)(minimum.y, p.y - 2), (std::min)(minimum.z, p.z - 2)};
            maximum = {(std::max)(maximum.x, p.x + 2), (std::max)(maximum.y, p.y + 3), (std::max)(maximum.z, p.z + 2)};
        }
        camera_->SetFarClip(Engine::CameraVisibility::RequiredFarClip(camera_->GetPosition(), minimum, maximum));
        camera_->Update();
    }

    const Engine::Matrix4x4 &view = camera_->GetViewMatrix();
    const Engine::Matrix4x4 &proj = camera_->GetProjectionMatrix();

    UpdatePlayerCameraAndTransform(view, proj, lightVP);
    // Arrival and placement can move the camera during the scene update.
    UpdateBackgroundObjects();

    if (IsWindowInactive()) {
        return;
    }

    UpdateDebugAndEffectObjects(view, proj, lightVP);

    // 初期マップが必要な編集・プレイ画面へ移った時だけ、最初の描画データを用意する。
    if (!initialStageGeometryReady_ && currentMode_ != AppMode::Title && currentMode_ != AppMode::StageSelect &&
        stageRenderer_) {
        stageRenderer_->BuildFromStageMap(stageMap_);
        initialStageGeometryReady_ = true;
    }
    UpdateStagePresentation(view, proj, lightVP);
    if (stageRenderer_ && player_ &&
        (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace)) {
        stageRenderer_->SetGoalVisual(isGoalReached_ ? GoalVisualState::Reached
                                      : player_->GetCollectedLevelKeys() >= objectiveKeyTotal_
                                          ? GoalVisualState::Ready
                                          : GoalVisualState::Locked);
    }
    UpdateRuntimeLevelObjects(view, proj, lightVP);

    UpdateWeatherParticles(view, proj);

    ApplySceneLighting(lightDir);

    UpdateClearColorForFrame();

    UpdateGameplayUserInterface();
    input_->FinishCameraMouseLookFrame();
}

// モードが変わった時だけ、カメラ・表示対象・演出状態を切り替える。
void GameRuntime::HandleModeChange() {
    if (currentMode_ == prevMode_) {
        return;
    }
    if (buildTrial_ && (currentMode_ == AppMode::Title || currentMode_ == AppMode::StageSelect)) {
        buildTrial_ = false;
        fogTrial_ = false;
    }

    // PostEffect表示で無効化したパーティクル表示を、天候を使うシーンへ持ち越さない。
    if (currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay ||
        currentMode_ == AppMode::GamePlayBlockPlace) {
        debugFlags_.showParticles = true;
    }
    if ((currentMode_ == AppMode::Title || currentMode_ == AppMode::StageSelect) && particleManager_) {
        // 継続型の嵐は寿命の長い雨・風を持つため、停止だけでなく残存粒子も破棄する。
        weatherRuntimeController_.StopStorm(*particleManager_);
        particleManager_->SetWeatherEmitterActive(false);
        particleManager_->SetAmbientCloudEmitterActive(false);
        particleManager_->ClearParticles();
    }

    bgmController_.Update(currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace);

    const bool leftEffectPresentation =
        (prevMode_ == AppMode::EffectPreview || prevMode_ == AppMode::EffectShowcase) &&
        (currentMode_ != AppMode::EffectPreview && currentMode_ != AppMode::EffectShowcase);
    if (leftEffectPresentation && particleManager_) {
        particleManager_->SetStormActive(false);
    }

    // モード別の初期値はシーン定義から取得し、必要な準備を同じ順序で行う。
    const auto &definition = SceneEntries::Get(GetCurrentSceneType());
    if (definition.initializePostProcess) {
        EnsurePostProcessInitialized();
    }
    if (definition.initializeSkinning) {
        EnsureSkinningEditorInitialized();
    }
    if (definition.showObjects) {
        debugFlags_.show3DObjects = *definition.showObjects;
    }
    if (definition.showTerrain) {
        debugFlags_.showTerrain = *definition.showTerrain;
    }
    if (definition.initializeTerrain) {
        EnsureTerrainInitialized();
    }
    if (definition.frameStage) {
        FrameEditorStage();
    }
    if (definition.terrain) {
        terrainObject_->SetPosition(definition.terrain->position);
        terrainObject_->SetScale(definition.terrain->scale);
    }
    if (definition.orbit) {
        const auto &orbit = *definition.orbit;
        camera_->ForceReset(orbit.useEffectPosition ? effectPreviewPosition_ : orbit.focus, orbit.distance,
                            orbit.angles);
    }
    if (definition.resetEffects) {
        effectShowcaseController_.Reset();
    }

    prevMode_ = currentMode_;
}

// ImGuiの入力とフレームを開始し、現在のモード用パネルを準備する。
void GameRuntime::BeginFrameImGui() {
    dxCommon_->BeginImGui();
#ifndef NDEBUG
    UpdateImGui();
#endif
}

// GUIがマウスを使用中か調べ、ゲーム側との同時操作を防ぐ。
bool GameRuntime::IsGuiCapturingMouse() {
#ifndef NDEBUG
    return ImGui::GetIO().WantCaptureMouse;
#else
    return false;
#endif
}

// 現在の光源方向から、影を描くためのカメラ行列を更新する。
Engine::Vector3 GameRuntime::UpdateLightCameraForFrame() {
    Engine::Vector3 lightDir = stageMap_.GetLightDirection();
    if (lightCamera_) {
        const Engine::Vector3 targetPos = player_ ? player_->GetPosition() : camera_->GetPosition();
        lightCamera_->Update(lightDir, targetPos);
    }
    return lightDir;
}

// エフェクト確認用のショートカット入力を処理する。
void GameRuntime::UpdateHitEffectShortcut() {
    if (currentMode_ == AppMode::PostEffectShowcase) {
        return;
    }
    if (!input_->TriggerKey(DIK_H) || !particleManager_) {
        return;
    }

    Engine::Vector3 effectPos = effectPreviewPosition_;
    if (currentMode_ != AppMode::EffectPreview && currentMode_ != AppMode::EffectShowcase) {
        effectPos = player_ ? player_->GetPosition() : Engine::Vector3{0.0f, 0.0f, 0.0f};
        effectPos.y += 0.9f;
    }

    if (currentMode_ == AppMode::EffectPreview || currentMode_ == AppMode::EffectShowcase) {
        if (IsCurrentEffectStorm()) {
            particleManager_->SetStormActive(false);
            particleManager_->ClearParticles();
            particleManager_->SetStormActive(true, {effectPreviewPosition_.x, 0.0f, effectPreviewPosition_.z});
        } else {
            EmitEffectPreviewBurst();
        }
    } else {
        particleManager_->EmitHitEffect(effectPos);
    }
}

// モードに応じて、共有カメラの周回・移動・ズーム入力を適用する。
void GameRuntime::UpdateSharedCameraControls(bool isGuiCaptured) {
    // 通常プレイとブロック配置中は同じ追従カメラを使用する。
    // 配置モードへ入った瞬間に Blender 形式の編集カメラへ切り替えると、
    // インベントリを開く前の視点が失われるため、ここでは更新しない。
    if (currentMode_ != AppMode::GamePlay && currentMode_ != AppMode::GamePlayBlockPlace &&
        currentMode_ != AppMode::GameClear && currentMode_ != AppMode::DebugView) {
        if (input_->GetMouseState().buttons[2]) {
            isGuiCaptured = !input_->PrepareCameraMouseLook(isGuiCaptured, true);
        }
        const bool invertEditorOrbit = currentMode_ == AppMode::StageEditor;
        camera_->UpdateBlenderStyle(input_.get(), isGuiCaptured, winApp_->GetHwnd(), invertEditorOrbit);
    }
}

// 背景のオブジェクトを現在の時間とカメラへ合わせて更新する。
void GameRuntime::UpdateBackgroundObjects() {
    if (skydomeObject_ && debugFlags_.showSkybox && !showSkyboxCubemap_) {
        skydomeObject_->SetPosition(camera_->GetPosition());
        skydomeObject_->SetCamera(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
        skydomeObject_->Update(Engine::Math::MakeIdentity4x4());
    }
    if (skybox_ && debugFlags_.showSkybox && showSkyboxCubemap_) {
        skybox_->SetCamera(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
        skybox_->Update(camera_->GetPosition());
    }
}

// デバッグ用の表示設定を、パーティクルの描画へ反映する。
void GameRuntime::UpdateParticleDebugVisibility() {
    if (particleManager_ && currentMode_ != AppMode::EffectPreview && currentMode_ != AppMode::EffectShowcase &&
        currentMode_ != AppMode::PostEffectShowcase && currentMode_ != AppMode::SkinningEditor) {
        particleManager_->SetDrawGPUParticleSphere(false);
    }
}

// 現在のシーンへ更新処理を振り分ける。
void GameRuntime::UpdateCurrentMode(const Engine::Matrix4x4 &lightVP, bool isGuiCaptured) {
    if (!sceneManager_) {
        return;
    }

    // 暗転中に遷移先を一度更新して、Spriteやカメラの初期値が露出するのを防ぐ。
    // 遷移元は更新せず、遷移先は黒画面の裏とフェードイン中に更新する。
    if (sceneFade_.CurrentPhase() == SceneFadePhase::FadingOut) {
        return;
    }

    const SceneType requestedScene = GetCurrentSceneType();
    if (sceneManager_->GetCurrentSceneType() != requestedScene) {
        sceneManager_->ChangeScene(requestedScene, *this);
    }

    sceneManager_->Update(*this, SceneUpdateContext{lightVP, isGuiCaptured});

    const SceneType sceneAfterUpdate = GetCurrentSceneType();
    if (sceneManager_->GetCurrentSceneType() != sceneAfterUpdate) {
        sceneManager_->ChangeScene(sceneAfterUpdate, *this);
    }
}

// 確定したカメラをプレイヤーへ渡し、描画用の変換を更新する。
void GameRuntime::UpdatePlayerCameraAndTransform(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                                 const Engine::Matrix4x4 &lightVP) {
    if (!player_) {
        return;
    }

    player_->SetCamera(view, proj);
    // 再現撮影でもGPUスキニングを更新する。nullptr更新だけでは頂点が生成されない。
    if (currentMode_ == AppMode::GamePlay || comparisonActive_ || dioramaCapture_) {
        player_->UpdateTransform(lightVP, dxCommon_.get());
    }
    if (currentMode_ == AppMode::DebugView) {
        // DebugView の見た目は StageMap と一致しないため、不可視のステージ壁を無効化する。
        player_->SetStageCollisionEnabled(false);
        player_->Update(input_.get(), stageMap_, camera_->GetRotation().y, lightVP, dxCommon_.get(), false, true);

        // 衝突判定後に確定した座標を追う。入力方向だけでカメラが先行する状態を防ぐ。
        camera_->SetFov(gameplayCameraController_.GetFov());
        gameplayCameraController_.SetFollowPlayerMode(true);
        gameplayCameraController_.Update(input_.get(), camera_.get(), winApp_.get(), player_.get());
        camera_->Update();
        player_->SetCamera(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());

        player_->UpdateTransform(lightVP, dxCommon_.get());

        // CG4 評価課題の装備は Animation モードではなく通常 DebugView で確認する。
        EnsureSkinningEditorInitialized();
        skinningEditor_.UpdateDebugViewAttachments(player_->GetSkinnedObject(), dxCommon_.get(), camera_.get(), lightVP,
                                                   particleManager_.get());
    } else if (currentMode_ == AppMode::GamePlayBlockPlace) {
        // 配置中もプレイ時の追従カメラを継続し、切り替え前の距離と角度を保持する。
        // 右スティックの上下入力とトリガーによるズームもこの経路で処理する。
        player_->SetStageCollisionEnabled(true);
        camera_->SetFov(gameplayCameraController_.GetFov());
        gameplayCameraController_.SetFollowPlayerMode(true);
        if (!isGamePaused_ && (!blockInventoryUI_ || !blockInventoryUI_->IsActive())) {
            gameplayCameraController_.Update(input_.get(), camera_.get(), winApp_.get(), player_.get(), true);
        }
        camera_->Update();
        player_->SetCamera(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
        player_->UpdateTransform(lightVP, dxCommon_.get());
    } else if (currentMode_ != AppMode::GamePlay) {
        player_->SetStageCollisionEnabled(true);
        player_->UpdateTransform(lightVP, dxCommon_.get());
    }
}

// ウィンドウが操作対象から外れているかを判定する。
bool GameRuntime::IsWindowInactive() {
    static const bool entryVerification = [] {
        char value[2]{};
        return GetEnvironmentVariableA("CG2_ENTRY_VERIFY", value, sizeof(value)) == 1 && value[0] == '1';
    }();
    if (entryVerification) {
        return false;
    }
    if (dxCommon_ && dxCommon_->IsPerformanceCaptureActive()) {
        return false;
    }
    // 明示的な再現撮影中は、ツールへフォーカスが移っても描画更新を継続する。
    if (comparisonActive_ || trialVerification_ || dioramaCapture_) {
        return false;
    }
    return GetActiveWindow() != winApp_->GetHwnd();
}

// デバッグ形状とエフェクト確認用オブジェクトの変換を更新する。
void GameRuntime::UpdateDebugAndEffectObjects(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                              const Engine::Matrix4x4 &lightVP) {
    if (debugFlags_.show3DObjects && currentMode_ == AppMode::DebugView) {
        for (auto &obj : objectList_) {
            if (obj) {
                obj->SetCamera(view, proj);
                obj->Update(lightVP);
            }
        }
    }

    // Terrain は通常デバッグオブジェクトとは別の表示項目として更新する。
    // Show 3D Objectsを切っても、Show Terrainが有効なら地形だけを確認できる。
    if (debugFlags_.showTerrain && currentMode_ == AppMode::DebugView) {
        EnsureTerrainInitialized();
        // DebugView はプレイヤー確認が主目的なので、地形を足元へ寄せて扱いやすい縮尺にする。
        terrainObject_->SetPosition({0.0f, -0.45f, 0.0f});
        terrainObject_->SetScale({0.25f, 0.25f, 0.25f});
        terrainObject_->SetCamera(view, proj);
        terrainObject_->Update(lightVP);
    }

    if ((currentMode_ == AppMode::SkinningEditor || currentMode_ == AppMode::EffectPreview ||
         currentMode_ == AppMode::EffectShowcase || currentMode_ == AppMode::PostEffectShowcase)) {
        EnsureTerrainInitialized();
        terrainObject_->SetCamera(view, proj);
        terrainObject_->Update(lightVP);
    }
}

// ステージの見た目やギミックの変化を、描画側へ反映する。
void GameRuntime::UpdateStagePresentation(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                          const Engine::Matrix4x4 &lightVP) {
    // ステージエディターで外部レベルを確認している間は、グリッドステージを重ねない。
    const bool showNativeStage = !(currentMode_ == AppMode::StageEditor && blenderStageActive_);

    if (stageRenderer_ && showNativeStage) {
        stageRenderer_->SetIsEditorMode(currentMode_ == AppMode::StageEditor);
        stageRenderer_->SetCamera(view, proj);
        stageRenderer_->Update(stageMap_, lightVP);
    }

    if (stageRenderer_ && player_ && showNativeStage) {
        stageRenderer_->UpdateCloudTransparency(camera_->GetPosition(), player_->GetPosition());
    }

    if (mapCursor_ && showNativeStage &&
        (currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlayBlockPlace)) {
        mapCursor_->SetCamera(view, proj);
        mapCursor_->Update(lightVP);
    }
}

// 天候と地形の高さに合わせて、雨・雪などの粒子を更新する。
void GameRuntime::UpdateWeatherParticles(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj) {
    if (debugFlags_.showSprite && currentMode_ == AppMode::DebugView) {
        sprite_->Update();
    }
    if (!debugFlags_.showParticles || !particleManager_ || !textureManager_) {
        return;
    }

    const bool usesStageWeather = currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay ||
                                  currentMode_ == AppMode::GamePlayBlockPlace;

    bool lightningFlashed = false;
    if (usesStageWeather) {
        if (const WeatherPreset *preset =
                WeatherPresetManager::GetInstance().GetPresetByName(stageMap_.GetWeatherPresetName())) {
            // プリセット編集内容をゲーム内の環境光と背景色へ即時反映する。
            stageMap_.SetClearColor(preset->clearColor);
            stageMap_.SetLightIntensity(preset->lightIntensity);
            stageMap_.SetLightColor(preset->lightColor);
            stageMap_.SetLightDirection(preset->lightDirection);
        }
        const Engine::Vector3 focusPosition = player_ ? player_->GetPosition() : Engine::Vector3{0.0f, 0.0f, 0.0f};
        WeatherRuntimeController::UpdateContext context{
            *particleManager_,
            *textureManager_,
            stageMap_,
            view,
            proj,
            focusPosition,
            stageMap_.GetWeatherPresetName(),
            false,
            [this](const std::string &name) { return LoadStormPreset(name); }};
        lightningFlashed = weatherRuntimeController_.Update(context);

        // スカイドームを使う実ゲーム中だけ、天候プリセットの環境要素を
        // 昼 -> 夕方 -> 夜 -> 朝へゆっくり連続補間する。
        const WeatherPreset *activePreset =
            WeatherPresetManager::GetInstance().GetPresetByName(stageMap_.GetWeatherPresetName());
        const bool isGameplayScene = currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace;
        gameplayDayNightActive_ = isGameplayScene && activePreset && activePreset->dayNightEnabled &&
                                  activePreset->stormPreset.empty() &&
                                  stageMap_.GetWeatherPresetName() != "Diorama" && !dioramaCapture_;
        if (gameplayDayNightActive_) {
            if (!isGamePaused_) {
                gameplayDayNightTimer_ += (Engine::SimulationTime::kFixedDeltaSeconds)*environmentTimeScale_;
            }
            constexpr float kCycleSeconds = 300.0f;
            const float cycle = std::fmod(gameplayDayNightTimer_, kCycleSeconds) / kCycleSeconds;
            const float scaledCycle = cycle * 4.0f;
            const size_t keyIndex = (std::min)(static_cast<size_t>(scaledCycle), size_t{3});
            float blend = scaledCycle - static_cast<float>(keyIndex);
            blend = blend * blend * (3.0f - 2.0f * blend);

            struct EnvironmentKey {
                Engine::Vector4 clear;
                Engine::Vector4 sky;
                Engine::Vector4 cloud;
                Engine::Vector3 lightColor;
                Engine::Vector3 lightDirection;
                float lightIntensity;
            };
            const EnvironmentKey keys[] = {{{0.26f, 0.61f, 0.94f, 1.0f},
                                            {0.94f, 0.98f, 1.08f, 1.0f},
                                            {0.90f, 0.95f, 1.0f, 0.20f},
                                            {1.0f, 0.98f, 0.92f},
                                            {0.5f, -1.0f, 0.5f},
                                            1.08f},
                                           {{0.88f, 0.30f, 0.14f, 1.0f},
                                            {1.10f, 0.48f, 0.24f, 1.0f},
                                            {1.0f, 0.58f, 0.40f, 0.24f},
                                            {1.0f, 0.48f, 0.20f},
                                            {-0.8f, -0.22f, 0.3f},
                                            0.68f},
                                           {{0.012f, 0.022f, 0.085f, 1.0f},
                                            {0.10f, 0.16f, 0.34f, 1.0f},
                                            {0.16f, 0.24f, 0.46f, 0.17f},
                                            {0.30f, 0.46f, 0.88f},
                                            {0.2f, -0.72f, -0.4f},
                                            0.24f},
                                           {{0.44f, 0.18f, 0.32f, 1.0f},
                                            {0.66f, 0.34f, 0.56f, 1.0f},
                                            {0.72f, 0.52f, 0.76f, 0.21f},
                                            {1.0f, 0.62f, 0.54f},
                                            {0.75f, -0.30f, 0.2f},
                                            0.58f},
                                           {{0.26f, 0.61f, 0.94f, 1.0f},
                                            {0.94f, 0.98f, 1.08f, 1.0f},
                                            {0.90f, 0.95f, 1.0f, 0.20f},
                                            {1.0f, 0.98f, 0.92f},
                                            {0.5f, -1.0f, 0.5f},
                                            1.08f}};

            const EnvironmentKey &from = keys[keyIndex];
            const EnvironmentKey &to = keys[keyIndex + 1];
            stageMap_.SetClearColor(Engine::Math::Lerp(from.clear, to.clear, blend));
            stageMap_.SetLightColor(Engine::Math::Lerp(from.lightColor, to.lightColor, blend));
            stageMap_.SetLightDirection(Engine::Math::Lerp(from.lightDirection, to.lightDirection, blend));
            stageMap_.SetLightIntensity(from.lightIntensity + (to.lightIntensity - from.lightIntensity) * blend);
            gameplaySkyTint_ = Engine::Math::Lerp(from.sky, to.sky, blend);
            particleManager_->SetAmbientCloudColor(Engine::Math::Lerp(from.cloud, to.cloud, blend));
        }
    } else {
        gameplayDayNightActive_ = false;
        // エフェクト編集系ではステージ天候を上書きせず、発生済みエフェクトだけ更新する。
        particleManager_->SetWeatherEmitterActive(false);
        // タイトルだけは専用の明るい雲パーティクルを継続する。
        if (currentMode_ != AppMode::Title) {
            particleManager_->SetAmbientCloudEmitterActive(false);
        }
        const StageParticleCollisionWorld collisionWorld(stageMap_);
        particleManager_->Update(Engine::SimulationTime::kFixedDeltaSeconds, view, proj,
                                 player_ ? player_->GetPosition() : Engine::Vector3{0.0f, 0.0f, 0.0f}, &collisionWorld);
        lightningFlashed = particleManager_->ConsumeStormLightningFlash();
    }

    if (lightningFlashed) {
        effectShowcaseController_.NotifyImpact();
    }
}
// シーンの天候・時間帯・プレイヤー状態から光源設定を適用する。
void GameRuntime::ApplySceneLighting(const Engine::Vector3 &lightDir) {
    object3dCommon_->SetLightDirection(lightDir);
    object3dCommon_->SetLightColor(
        Engine::Vector4(stageMap_.GetLightColor().x, stageMap_.GetLightColor().y, stageMap_.GetLightColor().z, 1.0f));
    const bool isEffectPresentation = currentMode_ == AppMode::EffectPreview || currentMode_ == AppMode::EffectShowcase;
    object3dCommon_->SetLightIntensity(isEffectPresentation ? 0.18f : stageMap_.GetLightIntensity());
    object3dCommon_->SetCameraPosition(camera_->GetPosition());
    object3dCommon_->ClearPointLights();
    if (currentMode_ == AppMode::GamePlay && isGoalReached_ && starGetPresentation_.Active()) {
        object3dCommon_->AddPointLight(starGetPresentation_.LightPosition(), .65f, {1, .82f, .3f, 1}, 5);
    }

    const bool isPlayerScene = currentMode_ == AppMode::DebugView || currentMode_ == AppMode::StageEditor ||
                               currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace;
    if (player_ && isPlayerScene) {
        player_->SetGlow(playerGlow_);
        // The model faces -Z at yaw zero (movement adds PI to its yaw).
        const float yaw = player_->GetFacingYaw();
        const Engine::Vector3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
        Engine::Vector3 lampPosition = player_->GetPosition();
        lampPosition.x += forward.x * 0.22f * player_->GetVisualScale();
        lampPosition.y += 1.4f * player_->GetVisualScale();
        lampPosition.z += forward.z * 0.22f * player_->GetVisualScale();
        const Engine::Vector3 lampDirection{forward.x, -0.22f, forward.z};
        if (playerLightIntensity_ > 0.001f) {
            object3dCommon_->AddSpotLight(lampPosition, lampDirection, playerLightIntensity_, playerLightColor_, 10.0f,
                                          std::cos(16.0f * Engine::Math::kPi / 180.0f),
                                          std::cos(29.0f * Engine::Math::kPi / 180.0f));
        }
    }

    if (isEffectPresentation) {
        const bool isStorm = IsCurrentEffectStorm();
        const float remaining = effectShowcaseController_.GetLightRatio();
        const float lightEnvelope = remaining * remaining;
        const Engine::Vector4 sourceColor =
            isStorm && particleManager_                    ? particleManager_->GetStormSettings().lightningColor
            : effectPreviewHitSettings_.lightningCount > 0 ? effectPreviewHitSettings_.lightningColor
                                                           : effectPreviewHitSettings_.coreColor;
        const Engine::Vector4 lightColor = {std::clamp(sourceColor.x, 0.0f, 1.0f),
                                            std::clamp(sourceColor.y, 0.0f, 1.0f),
                                            std::clamp(sourceColor.z, 0.0f, 1.0f), 1.0f};
        const float lightIntensity = isStorm && particleManager_
                                         ? particleManager_->GetStormSettings().pointLightPower * lightEnvelope
                                         : (1.8f + effectPreviewHitSettings_.brightness * 2.8f) * lightEnvelope;
        const Engine::Vector3 lightPosition =
            isStorm && particleManager_ ? particleManager_->GetStormLightningPosition() : effectPreviewPosition_;
        object3dCommon_->AddPointLight(lightPosition, lightIntensity, lightColor, 18.0f);
    } else if (weatherRuntimeController_.IsStormActive() && particleManager_) {
        // 嵐の雷光はプレイヤーライトを消さず、追加ライトとして重ねる。
        const float lightningEnvelope = effectShowcaseController_.GetLightRatio();
        if (lightningEnvelope > 0.0f) {
            const auto &storm = particleManager_->GetStormSettings();
            object3dCommon_->AddPointLight(particleManager_->GetStormLightningPosition(),
                                           storm.pointLightPower * lightningEnvelope * lightningEnvelope,
                                           storm.lightningColor, 24.0f);
        }
    }
}

// シーンと天候に合わせて、背景のクリア色を決める。
void GameRuntime::UpdateClearColorForFrame() {

    if (postProcessInitialized_) {
        postProcess_.SetClearColor(stageMap_.GetClearColor());
    }
    const bool stormBackdrop = IsCurrentEffectStorm();
    if (stormBackdrop) {
        dxCommon_->SetClearColor(0.012f, 0.018f, 0.045f, 1.0f);
    } else {
        const Engine::Vector4 &clear = stageMap_.GetClearColor();
        dxCommon_->SetClearColor(clear.x, clear.y, clear.z, clear.w);
    }
}

// 操作デバイス・鍵の回収数・配置状態に合わせて、ゲーム内UIを更新する。
void GameRuntime::UpdateGameplayUserInterface() {
    if (currentMode_ == AppMode::GamePlay && !isGoalReached_ && input_->TriggerKey(DIK_F1)) {
        showControlHelp_ = !showControlHelp_;
        tutorialSprite_->SetTexture(textureManager_->LoadTexture(
            showControlHelp_
                ? "Resources/UI/adventure/help.png"
                : (rotationTrial_ ? "Resources/UI/campaign/rotation-play.png" : "Resources/UI/adventure/play.png")));
        tutorialSprite_->SetPosition(showControlHelp_ ? Engine::Vector2{24, 24} : Engine::Vector2{24, 651});
        tutorialSprite_->SetSize(showControlHelp_ ? Engine::Vector2{1000, 155} : Engine::Vector2{1000, 40});
        controllerTutorialSprite_->SetTexture(textureManager_->LoadTexture(
            showControlHelp_ ? "Resources/UI/adventure/help-pad.png"
                             : (rotationTrial_ ? "Resources/UI/campaign/rotation-play-pad.png"
                                               : "Resources/UI/adventure/play-pad.png")));
        controllerTutorialSprite_->SetPosition(showControlHelp_ ? Engine::Vector2{24, 24} : Engine::Vector2{24, 651});
        controllerTutorialSprite_->SetSize(showControlHelp_ ? Engine::Vector2{1000, 155} : Engine::Vector2{1000, 40});
    }
    if (keyProgressSprite_ && player_ &&
        (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace)) {
        const int count = player_->GetCollectedLevelKeys();
        if (count != shownKeyCount_ || objectiveKeyTotal_ != shownKeyTotal_) {
            shownKeyCount_ = count;
            shownKeyTotal_ = objectiveKeyTotal_;
            const std::string path = objectiveKeyTotal_ <= 16 && count <= objectiveKeyTotal_
                                         ? "Resources/UI/adventure/keys-" + std::to_string(count) + "-" +
                                               std::to_string(objectiveKeyTotal_) + ".png"
                                         : "Resources/UI/adventure/keys-many.png";
            keyProgressSprite_->SetTexture(textureManager_->LoadTexture(path));
        }
        keyProgressSprite_->Update();
    }
    if ((gameOver_ && gameOver_->IsActive()) || (startIntro_ && startIntro_->BlocksInput())) {
        return;
    }
    // 区間が変わった時だけ操作帯を差し替え、毎フレームの画像・定数更新を増やさない。
    const int harborGuide = currentMode_ == AppMode::GamePlay && !showControlHelp_ && player_
                                ? HarborActionGuide::At(stageMap_.GetLoadedFileName(), player_->GetPosition())
                                : -1;
    if (harborGuide >= 0 && (harborGuide != shownHarborGuide_ || input_->TriggerKey(DIK_F1))) {
        const auto prefix = "Resources/UI/campaign/harbor-guide-" + std::to_string(harborGuide);
        tutorialSprite_->SetTexture(textureManager_->LoadTexture(prefix + ".png"));
        controllerTutorialSprite_->SetTexture(textureManager_->LoadTexture(prefix + "-pad.png"));
    } else if (harborGuide < 0 && shownHarborGuide_ >= 0 && !showControlHelp_ && currentMode_ == AppMode::GamePlay) {
        tutorialSprite_->SetTexture(textureManager_->LoadTexture(
            rotationTrial_ ? "Resources/UI/campaign/rotation-play.png" : "Resources/UI/adventure/play.png"));
        controllerTutorialSprite_->SetTexture(textureManager_->LoadTexture(
            rotationTrial_ ? "Resources/UI/campaign/rotation-play-pad.png" : "Resources/UI/adventure/play-pad.png"));
    }
    shownHarborGuide_ = harborGuide;
    if (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace) {
        if (objectiveGuideSprite_) {
            objectiveGuideSprite_->Update();
        }
    }
    if (currentMode_ == AppMode::GamePlay && player_ && hasGoalGuideTarget_ && !isGoalReached_ &&
        goalDirectionSprite_) {
        const Engine::Vector3 playerPosition = player_->GetPosition();
        const float directionX = goalGuideTarget_.x - playerPosition.x;
        const float directionZ = goalGuideTarget_.z - playerPosition.z;
        const float worldAngle = std::atan2(directionX, directionZ);
        const float cameraYaw = camera_ ? camera_->GetRotation().y : 0.0f;
        goalDirectionSprite_->SetRotation(worldAngle - cameraYaw);
        goalDirectionSprite_->Update();
    }
    if (currentMode_ == AppMode::StageSelect) {
        const std::string prefix = "Resources/UI/adventure/select-" +
                                   std::string(stageSelect_->HasLoadFailed() ? "error-" : "") +
                                   std::to_string(stageSelect_->GetSelectedIndex());
        stageSelectGuideSprite_->SetTexture(textureManager_->LoadTexture(prefix + ".png"));
        stageSelectGuideXboxSprite_->SetTexture(textureManager_->LoadTexture(prefix + "-pad.png"));
        if (stageSelectGuideSprite_) {
            stageSelectGuideSprite_->Update();
        }
        if (stageSelectGuideXboxSprite_) {
            stageSelectGuideXboxSprite_->Update();
        }
    }

    if (gameplayUIManager_) {
        gameplayUIManager_->Update(currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace,
                                   player_.get(), camera_.get(), lightCamera_.get());
    }

    if (isGamePaused_) {
        const auto prefix = "Resources/UI/adventure/pause-" + std::to_string(pauseMenuSelection_);
        RefreshMenuSprites(prefix, pauseKeyboardSprite_.get(), pauseXboxSprite_.get());
        return;
    }

    if (blockInventoryUI_ && (!stageRenderer_ || !stageRenderer_->IsTurning())) {
        bool isPlayOrPlace = (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace);
        blockInventoryUI_->Update(input_.get(), winApp_.get(), isPlayOrPlace, &stageMap_,
                                  player_ && player_->IsGrounded() && !player_->IsOnLadder());

        if (blockInventoryUI_->ConsumeUseRequest()) {
            // 持ち出しクリックを、そのまま地形への設置クリックとして扱わない。
            placeMouseWasDown_ = input_->GetMouseState().buttons[0];
            const bool wasPlacing = currentMode_ == AppMode::GamePlayBlockPlace;
            RequestSceneChange(SceneType::GamePlayBlockPlace);
            Engine::Vector3 pPos = player_ ? player_->GetPosition() : Engine::Vector3{0, 0, 0};
            // Start the preview one cell ahead, at the supporting floor height, not inside the player.
            const float yaw = player_ ? player_->GetFacingYaw() : 0.0f;
            const float fx = std::sin(yaw), fz = std::cos(yaw);
            const int dx = std::abs(fx) > std::abs(fz) ? (fx > 0 ? 1 : -1) : 0;
            const int dz = dx == 0 ? (fz > 0 ? 1 : -1) : 0;
            if (!wasPlacing) {
                mapCursor_->SetIndex({static_cast<int>(std::floor(pPos.x + .5f)) + dx,
                                      (std::max)(0, static_cast<int>(std::floor(pPos.y - .01f))),
                                      static_cast<int>(std::floor(pPos.z + .5f)) + dz},
                                     stageMap_);
            }
            blockPlacementController_.SetPlaceBlockType(blockInventoryUI_->GetSelectedBlockType());
            blockPlacementController_.SetPlaceCustomId(blockInventoryUI_->GetSelectedCustomId());
        }
    }

    // 通常プレイ、インベントリ、配置モードのどの更新経路でも
    // 対応する操作ガイドのSprite定数バッファを更新する。
    const bool isInventoryOpen = blockInventoryUI_ && blockInventoryUI_->IsActive();
    if (currentMode_ == AppMode::GamePlay && !isInventoryOpen) {
        if (tutorialSprite_) {
            tutorialSprite_->Update();
        }
        if (controllerTutorialSprite_) {
            controllerTutorialSprite_->Update();
        }
    }
    if (isInventoryOpen) {
        if (inventoryTutorialSprite_) {
            inventoryTutorialSprite_->Update();
        }
        if (controllerInventoryTutorialSprite_) {
            controllerInventoryTutorialSprite_->Update();
        }
    } else if (currentMode_ == AppMode::GamePlayBlockPlace) {
        if (placementTutorialSprite_) {
            placementTutorialSprite_->Update();
        }
        if (controllerPlacementTutorialSprite_) {
            controllerPlacementTutorialSprite_->Update();
        }
    }
}

// デバッグ表示中の入力・プレイヤー・カメラを更新する。
void GameRuntime::UpdateDebugView() {
    if (input_->TriggerKey(DIK_SPACE)) {
        particleManager_->Emit({0, 0, 0}, 10);
    }

    // DebugView では StageEditor のカーソル操作を呼ばない。
    // 同じ WASD 入力で編集カーソルとカメラまで動き、プレイヤーから離れる原因になるため。
}

// 編集を始める時と「全体を見る」で、現在の作業領域へステージ全体を収める。
void GameRuntime::FrameEditorStage() {
    float width = static_cast<float>(Engine::WinApp::kWindowWidth),
          height = static_cast<float>(Engine::WinApp::kWindowHeight);
#if defined(USE_IMGUI) && !defined(NDEBUG)
    if (ImGui::GetCurrentContext() && ImGui::GetIO().DisplaySize.x > 0) {
        width = ImGui::GetIO().DisplaySize.x;
        height = ImGui::GetIO().DisplaySize.y;
    }
#endif
    const auto layout = EditorWorkspaceLayout::Make(width, height, true);
    camera_->SetAspectRatio(layout.viewportWidth / layout.viewportHeight);
    camera_->SetFov(.65f);
    camera_->ForceReset({stageMap_.GetWidth() * .5f, stageMap_.GetHeight() * .5f, stageMap_.GetDepth() * .5f},
                        layout.FrameDistance(static_cast<float>(stageMap_.GetWidth()),
                                             static_cast<float>(stageMap_.GetHeight()),
                                             static_cast<float>(stageMap_.GetDepth())),
                        {.65f, 0, 0});
}
