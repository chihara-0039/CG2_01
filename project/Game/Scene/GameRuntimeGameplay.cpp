// プレイヤー操作、ステージルール、画面遷移、BGM更新を担当する。
#include "MathConstants.h"
#include "GameRuntime.h"
#include "Goal.h"
#include "../Stage/RotationIsland.h"
#include "../Stage/StageFootSurface.h"
#include "../Environment/WeatherPresetManager.h"
#include <algorithm>
#include <cmath>
#include <random>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// タイトル画面の案内を更新し、終了入力を受け付ける。
void GameRuntime::UpdateTitle() {
    titleTimer_ += Engine::SimulationTime::kFixedDeltaSeconds;

    if (menuExitKeyboardSprite_) {
        menuExitKeyboardSprite_->Update();
    }
    if (menuExitXboxSprite_) {
        menuExitXboxSprite_->Update();
    }

    if (input_->TriggerKey(DIK_ESCAPE) || input_->TriggerControllerButton(XINPUT_GAMEPAD_B)) {
        PostQuitMessage(0);
        return;
    }
}

// 選択状態を準備し、タイトルからステージ選択への遷移を要求する。
void GameRuntime::EnterStageSelectFromTitle() {
    if (stageSelect_) {
        stageSelect_->Initialize(object3dCommon_.get(), input_.get());
    }
    RequestSceneChange(SceneType::StageSelect);
}

// 操作・移動・ギミック・回転・失敗・ゴール判定を順に進める。
void GameRuntime::UpdateGamePlay() {
    if (islandTurnCamera_.Active()) {
        const bool turning = stageRenderer_ && stageRenderer_->IsTurning();
        const auto pose = islandTurnCamera_.Sample(turning ? stageRenderer_->GetTurnProgress() : 1.f);
        camera_->SetPosition(pose.position);
        camera_->SetRotation(pose.rotation);
        camera_->SetFov(pose.fov);
        camera_->Update();
        if (!turning) {
            islandTurnCamera_.Reset();
        }
    }
    // 地形の補間中は物理と再操作を止め、見た目と衝突形状の食い違いを踏ませない。
    if (stageRenderer_ && stageRenderer_->IsTurning()) {
        return;
    }
    const Engine::Matrix4x4 &lightVP = lightCamera_->GetViewProjectionMatrix();
    const int selectedRotation = player_ ? RotationIsland::NearestControl(stageMap_, player_->GetPosition()) : -1;
    const bool rotationControlInReach = selectedRotation >= 0;
    EnsurePostProcessInitialized();
    postEffectShowcaseController_.UpdateGameplay(*input_, postProcess_);

    if (isGoalReached_) {
        UpdateGoalCelebration();
        return;
    }

    // UI操作中はプレイヤー物理とゲーム用カメラを止め、現在の状態を保持する。
    if (isGamePaused_ || (blockInventoryUI_ && blockInventoryUI_->IsActive())) {
        return;
    }

    if (input_->TriggerKey(DIK_C) || input_->TriggerControllerButton(XINPUT_GAMEPAD_RIGHT_SHOULDER)) {
        useFirstPersonCamera_ = !useFirstPersonCamera_;
        if (useFirstPersonCamera_ && player_) {
            fpsCameraYaw_ = player_->GetFacingYaw();
            fpsCameraPitch_ = 0.0f;
        }
    }

    if (!useFirstPersonCamera_) {
        if (input_->TriggerKey(DIK_V) ||
            (input_->TriggerControllerButton(XINPUT_GAMEPAD_Y) && !rotationControlInReach)) {
            gameplayCameraController_.TogglePlayerFollow(player_.get());
        }
        camera_->SetFov(gameplayCameraController_.GetFov());
        gameplayCameraController_.Update(input_.get(), camera_.get(), winApp_.get(), player_.get());
        camera_->Update();
    } else {
        camera_->SetFov(0.9f);

        bool isGuiCaptured = input_->PushKey(DIK_LMENU) || input_->PushKey(DIK_RMENU);
#if defined(USE_IMGUI) && !defined(NDEBUG)

        isGuiCaptured = isGuiCaptured || ImGui::GetIO().WantCaptureMouse;
#endif
        isGuiCaptured = !input_->PrepareCameraMouseLook(isGuiCaptured);
        const auto &mouse = input_->GetMouseState();
        if (!isGuiCaptured) {
            fpsCameraYaw_ += mouse.x * .004f;
            fpsCameraPitch_ += mouse.y * .004f;
        }

        if (mouse.buttons[0] && !isGuiCaptured) {
            RECT rect;
            GetClientRect(winApp_->GetHwnd(), &rect);
            float clientWidth = static_cast<float>(rect.right - rect.left);
            float clientHeight = static_cast<float>(rect.bottom - rect.top);
            if (clientWidth > 0.0f && clientHeight > 0.0f) {
                float screenScaleX = static_cast<float>(Engine::WinApp::kWindowWidth) / clientWidth;
                float screenScaleY = static_cast<float>(Engine::WinApp::kWindowHeight) / clientHeight;
                float scaledMouseX = static_cast<float>(mouse.posX) * screenScaleX;
                float scaledMouseY = static_cast<float>(mouse.posY) * screenScaleY;

                const float edgeRatio = 0.15f;
                const float rotateSpeed = 0.03f;
                float leftEdge = Engine::WinApp::kWindowWidth * edgeRatio;
                float rightEdge = Engine::WinApp::kWindowWidth * (1.0f - edgeRatio);
                float topEdge = Engine::WinApp::kWindowHeight * edgeRatio;
                float bottomEdge = Engine::WinApp::kWindowHeight * (1.0f - edgeRatio);

                if (scaledMouseX < leftEdge) {
                    fpsCameraYaw_ -= rotateSpeed;
                } else if (scaledMouseX > rightEdge) {
                    fpsCameraYaw_ += rotateSpeed;
                }

                if (scaledMouseY < topEdge) {
                    fpsCameraPitch_ -= rotateSpeed;
                } else if (scaledMouseY > bottomEdge) {
                    fpsCameraPitch_ += rotateSpeed;
                }
            }
        }

        const float keyRotateSpeed = 0.03f;
        if (input_->PushKey(DIK_LEFT)) {
            fpsCameraYaw_ -= keyRotateSpeed;
        }
        if (input_->PushKey(DIK_RIGHT)) {
            fpsCameraYaw_ += keyRotateSpeed;
        }
        if (input_->PushKey(DIK_UP)) {
            fpsCameraPitch_ -= keyRotateSpeed;
        }
        if (input_->PushKey(DIK_DOWN)) {
            fpsCameraPitch_ += keyRotateSpeed;
        }
        const Engine::GamePadState &gamePad = input_->GetGamePadState();
        if (gamePad.connected) {
            fpsCameraYaw_ += gamePad.rightStickX * keyRotateSpeed * 1.5f;
            fpsCameraPitch_ -= gamePad.rightStickY * keyRotateSpeed * 1.5f;
        }
        fpsCameraPitch_ = std::clamp(fpsCameraPitch_, -1.4f, 1.4f);

        if (player_) {
            Engine::Vector3 playerPosition = player_->GetPosition();
            camera_->SetPosition({playerPosition.x, playerPosition.y + 1.2f, playerPosition.z});
            camera_->SetRotation({fpsCameraPitch_, fpsCameraYaw_, 0.0f});
        }
        camera_->Update();
    }

    if (gameplayUIManager_) {
        gameplayUIManager_->UpdateCameraGuide(currentMode_ == AppMode::GamePlay, input_.get(), winApp_.get());
    }

    if (selectedRotation >= 0 && (!blockInventoryUI_ || !blockInventoryUI_->IsActive()) && player_ &&
        player_->IsGrounded() && (input_->TriggerKey(DIK_F) || input_->TriggerControllerButton(XINPUT_GAMEPAD_Y))) {
        const auto &region = stageMap_.GetRotationRegions()[selectedRotation];
        const auto position = player_->GetPosition();
        const bool reverse =
            input_->PushKey(DIK_LSHIFT) || (input_->GetGamePadState().buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
        if (RotationIsland::Apply(stageMap_, position, reverse, region)) {
            blockPlacementController_.RotateUndo(reverse, region);
            stageRenderer_->BuildFromStageMap(stageMap_);
            stageMap_.ClearRebuildFlag();
            stageRenderer_->BeginRegionTurn(stageMap_, region, reverse);
            const Engine::Vector3 focus{region.x + (region.size - 1) * .5f, position.y + 6,
                                        region.z + (region.size - 1) * .5f};
            islandTurnCamera_.Begin({camera_->GetPosition(), camera_->GetRotation(), camera_->GetFov()}, focus,
                                    region.size);
            if (particleManager_) {
                particleManager_->EmitSceneEffect(Engine::ParticleManager::SceneEffect::Switch, position);
            }
            return;
        }
    }

    float fixedDeltaTime = Engine::SimulationTime::kFixedDeltaSeconds;
    totalTime_ += fixedDeltaTime;
    stageMap_.Update(fixedDeltaTime, player_ ? player_->GetPosition() : Engine::Vector3{0, 0, 0});
    stageRenderer_->UpdateEffect(stageMap_);

    if (player_) {
        float cameraYawForMovement = useFirstPersonCamera_ ? fpsCameraYaw_ : gameplayCameraController_.GetAngle();
        player_->SetStageCollisionEnabled(true);
        // PR1の自動撮影・検証は即復帰を維持し、対話プレイでだけ失敗演出へ進む。
        const bool deferFailure = !(comparisonActive_ || dioramaCapture_ || trialVerification_);
        const auto beforePosition = player_->GetPosition();
        const bool wasGrounded = player_->IsGrounded();
        const bool wasOnLadder = player_->IsOnLadder();
        const std::string_view beforeAction = player_->GetActionName();
        const bool switchWasActive = stageMap_.IsPSwitchActive();
        const int beforeKeys = player_->GetCollectedLevelKeys();
        player_->Update(input_.get(), stageMap_, cameraYawForMovement, lightVP, dxCommon_.get(), deferFailure, true);
        // 梯子への乗り降りとスイッチの切替は、状態が変わった瞬間だけ光を出す。
        if (particleManager_) {
            const auto p = player_->GetPosition();
            if (wasOnLadder != player_->IsOnLadder()) {
                particleManager_->EmitSceneEffect(Engine::ParticleManager::SceneEffect::Ladder, p);
            }
            if (switchWasActive != stageMap_.IsPSwitchActive()) {
                particleManager_->EmitSceneEffect(Engine::ParticleManager::SceneEffect::Switch, p);
            }
            // 近くの目標だけを低頻度で調べ、常時エフェクトの数と探索範囲を制限する。
            if (std::floor(totalTime_ * 3) != std::floor((totalTime_ - fixedDeltaTime) * 3)) {
                int emitted = 0;
                const int cx = static_cast<int>(std::floor(p.x + .5f));
                const int cy = static_cast<int>(std::floor(p.y + .5f));
                const int cz = static_cast<int>(std::floor(p.z + .5f));
                for (int y = cy - 2; y <= cy + 3 && emitted < 4; ++y) {
                    for (int z = cz - 5; z <= cz + 5 && emitted < 4; ++z) {
                        for (int x = cx - 5; x <= cx + 5 && emitted < 4; ++x) {
                            const auto *cell = stageMap_.GetCell(x, y, z);
                            if (!cell) {
                                continue;
                            }
                            const bool key = cell->type == BlockType::Key;
                            const bool goal = cell->type == BlockType::Goal && !isGoalReached_ &&
                                              player_->GetCollectedLevelKeys() >= objectiveKeyTotal_;
                            if (key || goal || cell->type == BlockType::BubblePickup) {
                                particleManager_->EmitSceneEffect(
                                    Engine::ParticleManager::SceneEffect::Glow,
                                    {static_cast<float>(x), y + .3f, static_cast<float>(z)}, key || goal);
                                ++emitted;
                            }
                        }
                    }
                }
            }
        }
        // 歩幅の判定は専用クラスへ渡し、ゲーム側では発生結果だけを描画へつなぐ。
        const auto step = footstepEmitter_.Update(beforePosition, player_->GetPosition(),
                                                  wasGrounded && player_->IsGrounded() && !player_->IsOnLadder());
        // 地上の歩幅と接地状態の変化から、一操作につき一度だけ効果を発生させる。
        if (particleManager_ && !player_->IsOnLadder()) {
            const auto position = player_->GetPosition();
            const bool grounded = player_->IsGrounded();
            const auto *weather = WeatherPresetManager::GetInstance().GetPresetByName(stageMap_.GetWeatherPresetName());
            const bool snow = weather && weather->impactEffect == "Snow";
            const bool rain = weather && weather->impactEffect == "Rain";
            const auto beforeSurface = StageFootSurface::Resolve(stageMap_, beforePosition, snow, rain);
            const auto surface = StageFootSurface::Resolve(stageMap_, position, snow, rain);
            const bool poundLanding = player_->ConsumePoundLanding();
            if (wasGrounded && !grounded && position.y > beforePosition.y + .01f) {
                particleManager_->EmitSurfaceContact(beforePosition, {}, .85f, beforeSurface);
            } else if (!wasGrounded && grounded) {
                particleManager_->EmitSurfaceContact(position, {}, poundLanding ? 2.f : 1.5f, surface);
            }
            // ダッシュ開始時だけ風の輪を出し、大跳びの踏み切りには強めの砂埃を足す。
            const std::string_view action = player_->GetActionName();
            if (action == "AirDash" && beforeAction != action) {
                particleManager_->EmitSceneEffect(Engine::ParticleManager::SceneEffect::Dash,
                                                  {position.x, position.y + .5f, position.z});
            }
            if (action == "WallJump" && beforeAction != action) {
                particleManager_->EmitSurfaceContact({position.x, position.y + .6f, position.z}, {}, .65f,
                                                     Engine::ContactSurface::Stone);
            }
            if (action == "LongJump" && wasGrounded && !grounded) {
                particleManager_->EmitSurfaceContact(
                    beforePosition,
                    {position.x - beforePosition.x, position.y - beforePosition.y, position.z - beforePosition.z}, 1.4f,
                    beforeSurface);
            }
            if (step) {
                particleManager_->EmitSurfaceContact(position, step->motion, step->strength, surface);
            }
            if (player_->GetCollectedLevelKeys() > beforeKeys) {
                particleManager_->EmitAdventureEffect(Engine::ParticleManager::AdventureEffect::Key,
                                                      {position.x, position.y + .7f, position.z});
            }
        }
        const bool contactFailure = player_->ConsumeFailure();
        if (deferFailure && (contactFailure || player_->GetPosition().y < -3.0f)) {
            // プレイヤーの1フレーム分の変位を秒単位へ直し、演出へ落下速度を渡す。
            BeginGameOver(!contactFailure, (player_->GetPosition().y - beforePosition.y) / fixedDeltaTime);
            return;
        }
    }

    if (stageMap_.NeedsRebuild()) {
        stageRenderer_->BuildFromStageMap(stageMap_);
        stageMap_.ClearRebuildFlag();
    }

    stageRespawnController_.Update(stageMap_, backupMap_, stageRenderer_.get(), player_.get(), &blockInventory_,
                                   &bubblePickupController_, &blockPlacementController_, &stageEditorController_,
                                   false);

    Engine::Vector3 pPos = player_ ? player_->GetPosition() : Engine::Vector3{};
    if (player_) {
        bubblePickupController_.Update(pPos);
    }

    // 全ての鍵の回収後だけスターを取得できる。シャボン玉は道具専用。
    // ゴール接触中のロック状態も保持し、未達成の理由をUIへ表示できるようにする。
    const bool isOnGoalPlatform =
        stageMap_.GetWeatherPresetName() != "Diorama" ||
        (player_ && player_->IsGrounded() && !player_->IsOnLadder() && player_->GetPosition().y >= 5.45f);
    const bool isTouchingGoal = player_ != nullptr && Goal::Check(pPos, {0.4f, 0.9f, 0.4f}, stageMap_);
    const bool hasCollectedAllPickups = player_ && player_->GetCollectedLevelKeys() >= objectiveKeyTotal_;
    isGoalBlocked_ = isTouchingGoal && !hasCollectedAllPickups;
    if (isTouchingGoal && isOnGoalPlatform && hasCollectedAllPickups && !isGoalReached_) {
        isGoalReached_ = true;
        isGoalBlocked_ = false;
        goalCelebrationTimer_ = 0.0f;
    }

    if ((input_->TriggerKey(DIK_B) || input_->TriggerControllerButton(XINPUT_GAMEPAD_LEFT_SHOULDER)) && player_ &&
        player_->IsGrounded()) {
        if (blockInventoryUI_) {
            blockInventoryUI_->ToggleOpen();
        }
    }

    if (isGoalReached_) {
        UpdateGoalCelebration();
    }
}

// スター取得後のプレイヤー演出とカメラを進め、完了後にリザルトへ移る。
void GameRuntime::UpdateGoalCelebration() {
    if (!player_ || !camera_) {
        return;
    }
    if (!starGetPresentation_.Active()) {
        starGetPresentation_.Begin(object3dCommon_.get(), *player_, *camera_, stageMap_,
                                   hasGoalGuideTarget_ ? goalGuideTarget_ : player_->GetPosition());
    }
    const float dt = starGetPresentation_.DeltaTime();
    if (!IsWindowInactive()) {
        goalCelebrationTimer_ += dt;
    }
    starGetPresentation_.Update(goalCelebrationTimer_, *player_, *camera_, stageMap_, particleManager_.get(),
                                lightCamera_->GetViewProjectionMatrix(), !dioramaCapture_);

    if (starGetSprite_) {
        const float alpha = StarGet::Evaluate(goalCelebrationTimer_).caption;
        starGetSprite_->SetColor({1, 1, 1, alpha});
        starGetSprite_->Update();
    }
    if (dioramaCapture_) {
        return; // Keep the wide shot and final pose until recording ends.
    }
}

// 回転コースの設定とステージ選択から、結果に使う手帳ページを決める。
int GameRuntime::GetResultPageIndex() const {
    if (stageSelect_ && stageSelect_->GetSelectedFileName() == "rotationHarbor.txt") {
        return 0;
    }
    if (rotationTrial_) {
        return rotationResultPage_;
    }
    if (stageSelect_) {
        return stageSelect_->GetSelectedIndex();
    }
    return 0;
}
bool GameRuntime::IsResultAnimationVisible() {
    return sceneFade_.CurrentPhase() == SceneFadePhase::None && !IsWindowInactive();
}

// 手帳演出の完了を待ち、ステージ選択またはタイトルへ戻る入力を受け付ける。
void GameRuntime::UpdateGameClear(bool celebrationReady) {
    gameClearTimer_ += Engine::SimulationTime::kFixedDeltaSeconds;

    // 手帳の打刻が終わった後、画面を離れるまで背景の花火を繰り返す。
    if (!celebrationReady) {
        return;
    }

    // 次の打ち上げまでの待ち時間を使い、決まった拍子や左右対称の繰り返しを避ける。
    gameClearFireworkTimer_ -= Engine::SimulationTime::kFixedDeltaSeconds;
    if (particleManager_ && (!gameClearCelebrationStarted_ || gameClearFireworkTimer_ <= 0)) {
        static std::mt19937 random(std::random_device{}());
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const float group = unit(random);
        const int bursts = group < .55f ? 1 : (group < .93f ? 2 : 3);
        for (int i = 0; i < bursts; ++i) {
            // 花火の中心は本の外側に置き、高さと奥行きは一発ごとにばらつかせる。
            const float side = unit(random) < .5f ? -1.0f : 1.0f;
            const float x = side * (6.8f + unit(random) * 3.0f);
            const float y = -5.3f + unit(random) * 6.1f;
            const float z = 2.8f + unit(random) * 2.4f;
            particleManager_->EmitFireworkBurst({x, y, z});
        }
        gameClearFireworkTimer_ = .18f + unit(random) * .40f;
        gameClearCelebrationStarted_ = true;
    }

    if (clearGuideSprite_) {
        clearGuideSprite_->Update();
    }
    if (clearGuideXboxSprite_) {
        clearGuideXboxSprite_->Update();
    }
}

// 配置中のカーソル・高さ・回転・確定・取り消しとカメラを更新する。
bool GameRuntime::UpdateGamePlayBlockPlace() {
    blockPlacementController_.SetRotationIsland(rotationTrial_);
    EnsurePostProcessInitialized();
    postEffectShowcaseController_.UpdateGameplay(*input_, postProcess_);

    if (input_->TriggerKey(DIK_R) || input_->TriggerControllerButton(XINPUT_GAMEPAD_X)) {
        placeRotationY_ += Engine::Math::kHalfPi;
        if (placeRotationY_ >= 6.0f) {
            placeRotationY_ = 0.0f;
        }
    }

    stageEditorController_.HandleCursorInput(input_.get(), stageMap_, mapCursor_.get(), lightCamera_.get(),
                                             camera_.get());

    // 入力処理後の最新カーソル座標を配置プレビューと確定処理に使用する。
    const Int3 cursor = mapCursor_->GetIndex();
    if (player_) {
        blockPlacementController_.SetPlayerPosition(player_->GetPosition());
    }

    BlockType selectedType = BlockType::Ground;
    int selectedCustomId = 0;
    if (blockInventoryUI_) {
        selectedType = blockInventoryUI_->GetSelectedBlockType();
        selectedCustomId = blockInventoryUI_->GetSelectedCustomId();
        blockPlacementController_.SetPlaceBlockType(selectedType);
        blockPlacementController_.SetPlaceCustomId(selectedCustomId);
    }

    if (stageRenderer_) {
        const auto plan = blockPlacementController_.Evaluate(cursor, placeRotationY_);
        if (std::chrono::steady_clock::now() >= placementFeedbackUntil_) {
            buildStatus_ = PlacementStatus(plan.reason);
        }
        stageRenderer_->SetPlacementPreview(stageMap_, cursor, selectedType, selectedCustomId, placeRotationY_,
                                            plan.Ready() ? 1 : 2);
    }

    bool pointerUi = input_->PushKey(DIK_LMENU) || input_->PushKey(DIK_RMENU);
#if defined(USE_IMGUI) && !defined(NDEBUG)
    if (ImGui::GetCurrentContext()) {
        pointerUi = pointerUi || ImGui::GetIO().WantCaptureMouse;
    }
#endif
    // UIを触るために出したカーソルで、背後のブロックを誤配置しない。
    bool mouseJustPressed = !pointerUi && input_->GetMouseState().buttons[0] && !placeMouseWasDown_;
    placeMouseWasDown_ = input_->GetMouseState().buttons[0];
    bool mouseTrigger = false;
    if (mouseJustPressed && (!blockInventoryUI_ || !blockInventoryUI_->IsActive())) {
        mouseTrigger = true;
    }

    if (MenuNavigation::Confirm(*input_) || mouseTrigger) {
        if (blockPlacementController_.TryPlace(cursor, placeRotationY_)) {
            bool hasRest =
                (selectedType == BlockType::Ground) || blockInventory_.HasBlock(selectedType, selectedCustomId);
            if (!hasRest) {
                return true;
            }
        }
    }

    // 配置中のカメラは通常プレイと同じ追従カメラで更新する。
    // エディタ専用カメラを重ねて更新すると視点が跳ぶため、ここでは呼び出さない。
    return false;
}

// 選択入力を処理し、読み込みに成功したステージの開始状態を準備する。
bool GameRuntime::UpdateStageSelect() {
    if (menuExitKeyboardSprite_) {
        menuExitKeyboardSprite_->Update();
    }
    if (menuExitXboxSprite_) {
        menuExitXboxSprite_->Update();
    }
    stageSelect_->Update();
    // 入力直後も選択先に追従し、実時間の緩い脈動で操作可能な場所を示す。
    if (stageSelectAccentSprite_) {
        static const auto started = std::chrono::steady_clock::now();
        const float time = std::chrono::duration<float>(std::chrono::steady_clock::now() - started).count();
        const float pulse = std::sin(std::fmod(time, Engine::Math::kTwoPi) * 3.0f);
        stageSelectAccentSprite_->SetPosition({28 + pulse * 3, 258.0f + stageSelect_->GetSelectedIndex() * 76});
        stageSelectAccentSprite_->SetSize({40 + pulse * 2, 40 + pulse * 2});
        stageSelectAccentSprite_->Update();
    }
    if (stageSelect_->IsFnished()) {
        std::string path = "Resources/Stages/" + stageSelect_->GetSelectedFileName();
        if (!std::filesystem::exists(path) || !stageMap_.LoadFromFile(path)) {
            stageSelect_->ReportLoadFailure();
            return false;
        }
        {
            // グリッドステージ開始時はBlenderステージの衝突・Spawnを無効化する。
            blenderStageActive_ = false;
            if (player_) {
                player_->SetExternalCollisionBoxes(nullptr);
            }
            fogTrial_ = false;
            buildTrial_ = false;
            RefreshGoalGuideTarget();
            backupMap_ = stageMap_;
            stageRenderer_->BuildFromStageMap(stageMap_);

            playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());

            stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
            gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_,
                                                  stageSelect_->GetSelectedCameraPresetIndex());
            if (stageSelect_->GetSelectedFileName() == "dioramaRuins.txt") {
                gameplayCameraController_.ConfigureDiorama();
            }
            rotationTrial_ = false;
            showControlHelp_ = false;
            tutorialSprite_->SetTexture(textureManager_->LoadTexture("Resources/UI/adventure/play.png"));
            controllerTutorialSprite_->SetTexture(textureManager_->LoadTexture("Resources/UI/adventure/play-pad.png"));
            tutorialSprite_->SetPosition({24, 651});
            tutorialSprite_->SetSize({1000, 40});
            controllerTutorialSprite_->SetPosition({24, 651});
            controllerTutorialSprite_->SetSize({1000, 40});
            blockInventory_.Initialize(0);
            blockInventoryUI_->ResetForStage();
            placeRotationY_ = 0;
            placeMouseWasDown_ = input_->GetMouseState().buttons[0];
            useFirstPersonCamera_ = false;
            isGamePaused_ = false;
            InitializeBlockControllers();
            isGoalReached_ = false;
            isGoalBlocked_ = false;
            objectiveGuideStartedAt_ = std::chrono::steady_clock::now();
            objectiveGuideActive_ = true;
            const auto selectedFile = stageSelect_->GetSelectedFileName();
            const char *campaignFiles[] = {"rotationHarbor.txt", "rotationKingdom.txt", "rainwaterSanctuary.txt",
                                           "snowlightSummit.txt"};
            uint32_t guideTexture = objectiveGuideTexture_;
            for (int i = 0; i < 4; ++i) {
                if (selectedFile == campaignFiles[i]) {
                    guideTexture =
                        textureManager_->LoadTexture("Resources/UI/campaign/objective-" + std::to_string(i) + ".png");
                    break;
                }
            }
            if (objectiveGuideSprite_) {
                objectiveGuideSprite_->SetTexture(guideTexture);
                objectiveGuideSprite_->SetSize({960.0f, 72.0f});
                objectiveGuideSprite_->SetPosition({24.0f, 24.0f});
            }
            if (!stageMap_.GetRotationRegions().empty()) {
                tutorialSprite_->SetTexture(textureManager_->LoadTexture("Resources/UI/campaign/rotation-play.png"));
                controllerTutorialSprite_->SetTexture(
                    textureManager_->LoadTexture("Resources/UI/campaign/rotation-play-pad.png"));
            }
            startIntroPending_ = true;
        }
        return true;
    }
    return false;
}

// ステージからゴールと鍵の総数を調べ、クリア条件と案内先を更新する。
void GameRuntime::RefreshGoalGuideTarget() {
    hasGoalGuideTarget_ = false;
    objectiveKeyTotal_ = 0;
    for (int y = 0; y < stageMap_.GetHeight(); ++y) {
        for (int z = 0; z < stageMap_.GetDepth(); ++z) {
            for (int x = 0; x < stageMap_.GetWidth(); ++x) {
                const MapCell *cell = stageMap_.GetCell(x, y, z);
                if (cell && cell->type == BlockType::Key) {
                    ++objectiveKeyTotal_;
                }
                if (cell && cell->type == BlockType::Goal && !hasGoalGuideTarget_) {
                    goalGuideTarget_ = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
                    hasGoalGuideTarget_ = true;
                }
            }
        }
    }
}

// 現在のモードと入力状態から、必要なシーン切り替えを要求する。
void GameRuntime::UpdateSceneTransition() {
    if (gameOver_ && gameOver_->IsActive()) {
        return;
    }
    if (sceneFade_.CurrentPhase() != SceneFadePhase::None) {
        return;
    }

    if (startIntro_ && startIntro_->BlocksInput()) {
        // 演出中のESC/Bはポーズへ入れず、ステージ選択へ戻す。
        if (input_->TriggerKey(DIK_ESCAPE) || input_->TriggerControllerButton(XINPUT_GAMEPAD_B)) {
            if (player_) {
                player_->SetPosition(startIntro_->GetSpawnPosition());
                player_->SetRotation(startIntro_->GetSpawnRotation());
            }
            startIntro_->Cancel(camera_.get());
            ReturnToStageSelect();
        }
        return;
    }

    const bool isGameplayMode = currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace;
    if (!isGameplayMode) {
        isGamePaused_ = false;
        return;
    }

    // ブロック配置モードではBを配置キャンセル専用にする。
    if (currentMode_ == AppMode::GamePlayBlockPlace) {
        return;
    }

    // インベントリ中のBはインベントリ側だけで処理する。
    if (blockInventoryUI_ && blockInventoryUI_->IsActive()) {
        return;
    }

    if (input_->TriggerKey(DIK_ESCAPE) || input_->TriggerControllerButton(XINPUT_GAMEPAD_START)) {
        isGamePaused_ = !isGamePaused_;
        pauseMenuSelection_ = 0;
        return;
    }

    if (isGamePaused_) {
        UpdatePauseMenu();
    }
}

// ポーズ中だけ選択と決定を受け付け、選択した行の操作を実行する。
void GameRuntime::UpdatePauseMenu() {
    const int itemCount = static_cast<int>(PauseMenuAction::Count);
    pauseMenuSelection_ = MenuNavigation::Move(pauseMenuSelection_, itemCount, *input_);
    if (input_->TriggerControllerButton(XINPUT_GAMEPAD_B)) {
        isGamePaused_ = false;
        return;
    }

    // 従来のショートカットも、同じメニュー操作として扱う。
    auto action = static_cast<PauseMenuAction>(pauseMenuSelection_);
    struct Shortcut { BYTE key; WORD button; PauseMenuAction action; };
    static constexpr std::array<Shortcut, 2> kShortcuts{
        {{DIK_T, XINPUT_GAMEPAD_X, PauseMenuAction::Title}, {0, XINPUT_GAMEPAD_Y, PauseMenuAction::StageSelect}}};
    bool shortcutTriggered = false;
    for (const auto &shortcut : kShortcuts) {
        if ((shortcut.key != 0 && input_->TriggerKey(shortcut.key)) ||
            input_->TriggerControllerButton(shortcut.button)) {
            action = shortcut.action;
            shortcutTriggered = true;
            break;
        }
    }
    if (!shortcutTriggered && !MenuNavigation::Confirm(*input_)) {
        return;
    }

    // メニューの並びと実行処理を登録し、同じ決定処理から呼び出す。
    using Execute = void (*)(GameRuntime &);
    static constexpr std::array<Execute, 3> kActions{{
        [](GameRuntime &game) { game.isGamePaused_ = false; },
        [](GameRuntime &game) { game.ReturnToStageSelect(); },
        [](GameRuntime &game) {
            game.isGamePaused_ = false;
            game.RequestSceneChange(SceneType::Title);
        },
    }};
    const auto index = static_cast<size_t>(action);
    if (index < kActions.size()) {
        kActions[index](*this);
    }
}

// 選択画面の状態を準備し、プレイ中の演出を終えて戻る。
void GameRuntime::PrepareReturnToStageSelect() {
    const int selected = stageSelect_ ? stageSelect_->GetSelectedIndex() : 0;
    blockInventory_.Initialize(0);
    if (blockInventoryUI_) {
        blockInventoryUI_->ResetForStage();
    }
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    placeRotationY_ = 0;
    placeMouseWasDown_ = false;
    useFirstPersonCamera_ = false;
    stageMap_ = backupMap_;
    if (stageRenderer_) {
        stageRenderer_->BuildFromStageMap(stageMap_);
    }

    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    if (stageSelect_) {
        stageSelect_->Initialize(object3dCommon_.get(), input_.get(), selected);
    }
    isGoalReached_ = false;
    isGoalBlocked_ = false;
    isGamePaused_ = false;
    if (player_) {
        player_->Respawn();
    }
}

// メニューなどシーン外からの明示的な復帰コマンドを受け付ける。
void GameRuntime::ReturnToStageSelect() {
    PrepareReturnToStageSelect();
    RequestSceneChange(SceneType::StageSelect);
}

// 失敗時の操作を止め、プレイヤーとカメラの再挑戦演出を開始する。
void GameRuntime::BeginGameOver(bool fall, float fallVelocity) {
    if (!player_ || !gameOver_ || gameOver_->IsActive()) {
        return;
    }
    if (startIntro_) {
        startIntro_->Cancel(camera_.get());
    }
    isGamePaused_ = false;
    bgmController_.Update(false);
    if (!fall && particleManager_) {
        // 失敗時の一発だけ。主人公を覆わない小さな星色の破片と衝撃波に絞る。
        Engine::ParticleManager::HitEffectSettings hit{};
        hit.size = .55f;
        hit.brightness = .65f;
        hit.lifeScale = .7f;
        hit.slashCount = 0;
        hit.sparkCount = 14;
        hit.blueRatio = 0;
        hit.corePower = .25f;
        hit.crossPower = 0;
        hit.pillarPower = 0;
        hit.ringPower = .35f;
        hit.sparkColor = {.7f, .9f, 1, 1};
        hit.sparkSecondaryColor = {.85f, .7f, 1, 1};
        hit.coreColor = {.85f, .95f, 1, 1};
        hit.ringColor = {.55f, .8f, 1, 1};
        particleManager_->EmitHitEffect(player_->GetPosition(), hit);
    }
    gameOver_->Begin(camera_.get(), player_->GetPosition(), player_->GetRotation(), fall, fallVelocity);
}

// 配置シーンを離れる際に、一時的な回転とプレビューを片付ける。
void GameRuntime::FinishBlockPlacement() {
    placeRotationY_ = 0;
    if (stageRenderer_) {
        stageRenderer_->ClearPlacementPreview();
    }
}

// リザルトの選択位置と、その選択枠を同じタイミングで更新する。
void GameRuntime::SetResultMenuSelection(int selection) {
    resultMenuSelection_ = std::clamp(selection, 0, 1);
    const auto prefix = "Resources/UI/adventure/result-" + std::to_string(resultMenuSelection_);
    RefreshMenuSprites(prefix, clearGuideSprite_.get(), clearGuideXboxSprite_.get());
}

// キーボードとパッドの表示をまとめて更新し、選択枠のずれを防ぐ。
void GameRuntime::RefreshMenuSprites(const std::string &texturePrefix, Engine::Sprite *keyboardSprite,
                                     Engine::Sprite *gamepadSprite) {
    if (keyboardSprite) {
        keyboardSprite->SetTexture(textureManager_->LoadTexture(texturePrefix + ".png"));
        keyboardSprite->Update();
    }
    if (gamepadSprite) {
        gamepadSprite->SetTexture(textureManager_->LoadTexture(texturePrefix + "-pad.png"));
        gamepadSprite->Update();
    }
}
