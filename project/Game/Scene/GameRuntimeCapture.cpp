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

// 指定された検証・録画モードの準備を行い、必要なら自動チェックを開始する。
void GameRuntime::InitializeCaptureTools() {
    if (CaptureEnvironment("CG2_MOUSE_VERIFY") == "1") {
        VerifyMouseInput();
        return;
    }

    if (CaptureEnvironment("CG2_TEXTURE_VERIFY") == "1") {
        VerifyTextureCapacity();
        return;
    }

    const char *captions[] = {"baseline", "bubble", "scan", "trial_hint", "recording"};
    for (int i = 0; i < 5; ++i) {
        fogLabels_[i] = std::make_unique<Sprite>();
        fogLabels_[i]->Initialize(spriteCommon.get(), textureManager->LoadTexture(std::string("Resources/UI/PR1_01/") +
                                                                                  captions[i] + ".png"));
        fogLabels_[i]->SetPosition({36, 28});
        fogLabels_[i]->SetSize({1200, 130});
        fogLabels_[i]->Update();
    }
    fogLabels_[4]->SetPosition({1550, 30});
    fogLabels_[4]->SetSize({320, 65});
    fogLabels_[4]->Update();
    scanMeter_ = std::make_unique<Sprite>();
    scanMeter_->Initialize(spriteCommon.get(), 0);
    scanMeter_->SetPosition({38, 164});
    scanMeter_->SetColor({.12f, .85f, 1, 1});
    const auto comparison = CaptureEnvironment("CG2_COMPARE");
    for (int i = 0; i < 12; ++i) {
        buildLabels_[i] = std::make_unique<Sprite>();
        buildLabels_[i]->Initialize(
            spriteCommon.get(), textureManager->LoadTexture("Resources/UI/PR1_01/build-" + std::to_string(i) + ".png"));
        buildLabels_[i]->SetPosition({20, 20});
        buildLabels_[i]->SetSize({950, 110});
        buildLabels_[i]->Update();
    }
    for (int i = 0; i < 2; ++i) {
        buildCounts_[i] = std::make_unique<Sprite>();
        buildCounts_[i]->Initialize(spriteCommon.get(), textureManager->LoadTexture("Resources/UI/PR1_01/build-count-" +
                                                                                    std::to_string(i) + ".png"));
        buildCounts_[i]->SetPosition({990, 25});
        buildCounts_[i]->SetSize({270, 65});
        buildCounts_[i]->Update();
    }
    if (!CaptureEnvironment("CG2_BUILD_SHOT").empty() || CaptureEnvironment("CG2_BUILD_TRIAL") == "1" ||
        CaptureEnvironment("CG2_BUILD_VERIFY") == "1") {
        BeginBuildTrial();
        buildCapture_ = !CaptureEnvironment("CG2_BUILD_SHOT").empty();
        comparisonActive_ = buildCapture_;
        comparisonStarted_ = std::chrono::steady_clock::now();
    }
    if (CaptureEnvironment("CG2_TRIAL") == "1" || CaptureEnvironment("CG2_VERIFY_TRIAL") == "1") {
        BeginFogTrial();
    }
    if (CaptureEnvironment("CG2_VERIFY_TRIAL") == "1") {
        trialVerification_ = true;
    }
    if (comparison == "baseline" || comparison == "bubble" || comparison == "scan") {
        comparisonMode_ = comparison == "baseline" ? 0 : comparison == "bubble" ? 1 : 2;
        BeginFogTrial();
        fogExplorer_.SetMode(comparisonMode_);
        comparisonActive_ = true;
        comparisonStarted_ = std::chrono::steady_clock::now();
    }
    if (CaptureEnvironment("CG2_DIORAMA") == "1") {
        BeginDiorama();
    }
    if (!CaptureEnvironment("CG2_CINEMATIC_SHOT").empty()) {
        if (CaptureEnvironment("CG2_CINEMATIC_SHOT") != "title") {
            BeginFogTrial();
            fogTrial_ = false;
            dioramaCapture_ = true;
            stageMap_.LoadFromFile("Resources/Stages/tutorial.txt");
            backupMap_ = stageMap_;
            stageRenderer_->BuildFromStageMap(stageMap_);
            stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
            playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
            bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
            blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
            if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "arrival_transition") {
                sceneManager_->ChangeScene(SceneType::StageSelect, *this);
                // Regression fixture: the outgoing selection camera must never
                // become the arrival's gameplay destination.
                camera->SetPosition({70, 45, -65});
                camera->SetRotation({.2f, 1.4f, 0});
                camera->SetFov(.45f);
                camera->Update();
                startIntroPending_ = true;
                RequestSceneChange(SceneType::GamePlay);
            } else {
                startIntroPending_ = CaptureEnvironment("CG2_CINEMATIC_SHOT") == "arrival";
                OnSceneEntered(SceneType::GamePlay);
            }
        }
        if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "headlamp") {
            player_->SetPosition({3.0f, 0.5f, 1.0f});
            player_->SetRotation({0, 3.14159265f, 0});
            stageMap_.SetLightIntensity(0.12f);
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
        }
        if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "occlusion") {
            stageMap_.SetBlock(5, 0, 5, BlockType::Ground);
            stageRenderer_->BuildFromStageMap(stageMap_);
            player_->SetPosition({5.0f, 0.5f, 5.0f});
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
        }
        comparisonStarted_ = std::chrono::steady_clock::now();
    }
    const bool expeditionReview = CaptureEnvironment("CG2_CINEMATIC_SHOT") == "expedition";
    const bool placementReview = CaptureEnvironment("CG2_CINEMATIC_SHOT") == "placement";
    if (CaptureEnvironment("CG2_EXPEDITION") == "1" || expeditionReview) {
        ConfigureExpeditionCapture(expeditionReview, placementReview);
    }
    VerifyMenuNavigation();
    VerifyCampaignFlow();
    ConfigureRotationCapture();
    ConfigureCampaignCapture();
    if ((dxCommon->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_PLACEMENT") == "1") ||
        placementReview) {
        if (placementReview) {
            player_->SetPosition({15, 1.5f, 9});
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 7);
        }
        blockInventory_.AddBlock(BlockType::Wall, 1, 3);
        blockInventoryUI_->SelectShortcut(3);
        blockInventoryUI_->ConsumeUseRequest();
        blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
        blockPlacementController_.SetPlaceCustomId(3);
        mapCursor_->SetIndex({17, 1, 9}, stageMap_);
        RequestSceneChange(SceneType::GamePlayBlockPlace);
    }
    // FPS計測では録画・位置スクリプトを使わず、通常のチュートリアルを起動する。
    if (dxCommon->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_SCENE") == "tutorial") {
        blenderStageActive_ = false;
        player_->SetExternalCollisionBoxes(nullptr);
        fogTrial_ = false;
        buildTrial_ = false;
        stageMap_.LoadFromFile("Resources/Stages/tutorial.txt");
        backupMap_ = stageMap_;
        stageRenderer_->BuildFromStageMap(stageMap_);
        playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
        stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
        gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
        blockInventory_.Initialize(0);
        bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
        blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
        RefreshGoalGuideTarget();
        startIntroPending_ = false;
        sceneManager_->ChangeScene(SceneType::GamePlay, *this);
    }
}

// 自動撮影の入力・時間・録画終了条件を進める。
void GameRuntime::UpdateCaptureTools() {
    const auto campaignShot = CaptureEnvironment("CG2_CAMPAIGN_SHOT");
    if (!campaignShot.empty()) {
        // 初回のシェーダー準備を録画前に済ませ、最初のモーションを飛ばさない。
        if (campaignShot == "motions" && !comparisonRecordingStarted_) {
            static const auto warmupStarted = std::chrono::steady_clock::now();
            const float warmup = std::chrono::duration<float>(std::chrono::steady_clock::now() - warmupStarted).count();
            if (warmup < 2) {
                return;
            }
        }
        if (!comparisonRecordingStarted_) {
            FrameRecorder::Options options;
            options.name = "campaign-" + campaignShot;
            options.gifSeconds = campaignShot == "motions"                                 ? 18
                                 : (campaignShot == "star" || campaignShot == "particles") ? 12
                                                                                           : 8;
            const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
            options.directory = output.empty() ? "../generated/campaign-review" : output;
            if (!dxCommon->Recorder().Start(options)) {
                PostQuitMessage(2);
                return;
            }
            comparisonRecordingStarted_ = true;
            // シーンや録画の準備時間を含めず、演出を撮る時間を確保する。
            comparisonStarted_ = std::chrono::steady_clock::now();
        }
        const float elapsed =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
        // 同じ照明と画角で7クリップを比較する。確認用の再生は物理入力と分ける。
        if (campaignShot == "motions" && player_ && player_->GetSkinnedObject()) {
            constexpr const char *names[]{"Idle", "Walk", "Run", "Jump", "Fall", "Ladder", "StarGet"};
            const int phase = (std::min)(6, static_cast<int>(elapsed / 2.5f));
            auto *skin = player_->GetSkinnedObject();
            auto *model = skin->GetModel();
            const auto &motions = model->GetMotions();
            for (int index = 0; index < static_cast<int>(motions.size()); ++index) {
                if (motions[index].name == names[phase]) {
                    model->SetActiveMotionIndex(index);
                    const float local = elapsed - phase * 2.5f;
                    const bool once = phase == 3 || phase == 6;
                    const float time =
                        once ? (std::min)(local, motions[index].duration) : std::fmod(local, motions[index].duration);
                    skin->SetPlayAnimation(false);
                    skin->SetPlayCustomAnimation(false);
                    skin->ApplyMotion(time);
                    break;
                }
            }
        }
        // 同じ画角で8種類を順に再生し、形と軌跡を比較するための確認用撮影。
        if (campaignShot == "particles" && particleManager && player_) {
            static int previous = -1;
            const int phase = static_cast<int>(elapsed / 1.3f);
            if (phase != previous && phase < 8) {
                const auto p = player_->GetPosition();
                const Vector3 source{p.x + (phase >= 3 && phase <= 5 ? 1.3f : 0), p.y + (phase >= 6 ? 1.3f : .03f),
                                     p.z};
                particleManager->EmitAdventureEffect(static_cast<ParticleManager::AdventureEffect>(phase + 1), source,
                                                     {p.x, p.y + .8f, p.z});
                previous = phase;
            }
        }
        // 表紙の確認用撮影では、打刻後にTabで閉じ、再び開く実際の入力を送る。
        if (campaignShot == "clear" && CaptureEnvironment("CG2_JOURNAL_INSPECT") == "1") {
            static int lastPhase = 0;
            const int phase = elapsed < 4 ? 0 : elapsed < 6 ? 1 : 2;
            InputTestPlayback::Advance(*input, 0, 0,
                                       phase != lastPhase ? std::initializer_list<BYTE>{DIK_TAB}
                                                          : std::initializer_list<BYTE>{});
            lastPhase = phase;
        }
        if ((campaignShot == "rotation" || campaignShot == "rotation-dust") && rotationTrial_ &&
            !stageMap_.GetRotationRegions().empty()) {
            static int quarter = 0;
            const int target = elapsed < 3 ? 0 : elapsed < 6 ? 1 : 2;
            if (target != quarter) {
                const bool reverse = target == 2;
                const auto region = stageMap_.GetRotationRegions().front();
                if (RotationIsland::Apply(stageMap_, player_->GetPosition(), reverse, region)) {
                    blockPlacementController_.RotateUndo(reverse, region);
                    stageRenderer_->BuildFromStageMap(stageMap_);
                    stageMap_.ClearRebuildFlag();
                    stageRenderer_->BeginRegionTurn(stageMap_, region, reverse);
                    quarter = target;
                }
            }
        }
        if (elapsed > (campaignShot == "motions"                                 ? 17.5f
                       : (campaignShot == "star" || campaignShot == "particles") ? 12.0f
                                                                                 : 8.0f)) {
            if (dxCommon->Recorder().IsRecording()) {
                dxCommon->Recorder().Stop();
            }
            if (!dxCommon->Recorder().IsBusy()) {
                PostQuitMessage(0);
            }
        }
        return;
    }

    if (dxCommon->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_PLACEMENT") == "1") {
        InputTestPlayback::Advance(*input, 0, 0, {});
        InputTestPlayback::Mouse(*input, 0, 0);
        if (CaptureEnvironment("CG2_PERF_PLACEMENT_MOVE") == "1") {
            static int frame = 0;
            mapCursor_->SetIndex({17 + (frame++ / 5) % 3, 1, 9}, stageMap_);
        }
    }
    const auto cinematic = CaptureEnvironment("CG2_CINEMATIC_SHOT");
    if (!cinematic.empty()) {
        static bool triggered = false;
        static bool framingOk = true;
        static int trackedFrames = 0;
        static float maxNdcX = 0, maxNdcY = 0;
        if (cinematic == "arrival_transition" && startIntro_ && startIntro_->BlocksInput() &&
            startIntro_->IsPlayerVisible()) {
            const auto p = player_->GetPosition(), c = camera->GetPosition(), r = camera->GetRotation();
            const float x = p.x - c.x, y = p.y + .8f - c.y, z = p.z - c.z;
            const float depth =
                x * std::sin(r.y) * std::cos(r.x) - y * std::sin(r.x) + z * std::cos(r.y) * std::cos(r.x);
            const float nx =
                (x * std::cos(r.y) - z * std::sin(r.y)) / (depth * std::tan(camera->GetFov() / 2) * (1280.0f / 720));
            const float ny =
                (x * std::sin(r.y) * std::sin(r.x) + y * std::cos(r.x) + z * std::cos(r.y) * std::sin(r.x)) /
                (depth * std::tan(camera->GetFov() / 2));
            maxNdcX = (std::max)(maxNdcX, std::abs(nx));
            maxNdcY = (std::max)(maxNdcY, std::abs(ny));
            framingOk = framingOk && depth > 0 && std::abs(nx) < .56f && std::abs(ny) < .56f;
            ++trackedFrames;
        }
        static std::ofstream trace("../generated/cinematic-review/trace-" + cinematic + ".csv");
        const auto cp = camera->GetPosition(), pp = player_->GetPosition();
        const auto cr = camera->GetRotation();
        trace << pp.x << "," << pp.y << "," << pp.z << "," << cp.x << "," << cp.y << "," << cp.z << "," << cr.x << ","
              << cr.y << "," << camera->GetFov() << "\n";
        const float elapsed =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
        if (cinematic == "headlamp") {
            player_->SetRotation({0, 3.14159265f + std::sin(elapsed * 0.8f) * 0.65f, 0});
        }
        if (cinematic == "occlusion" && elapsed > 4.0f) {
            static bool movedToClear = false;
            if (!movedToClear) {
                player_->SetPosition({1.0f, 0.5f, 1.0f});
                gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
                movedToClear = true;
            }
        }
        if (cinematic == "placement") {
            InputTestPlayback::Advance(*input, 0, 0, {});
            InputTestPlayback::Mouse(*input, 0, 0);
            mapCursor_->SetIndex({elapsed < 4.0f ? 17 : 15, 1, 9}, stageMap_);
            gameplayCameraController_.SetAngle(5.55f + std::sin(elapsed * .7f) * .25f);
        }
        if (!comparisonRecordingStarted_) {
            FrameRecorder::Options options;
            options.name = "cinematic-" + cinematic;
            options.gifSeconds = 10;
            const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
            if (!output.empty()) {
                options.directory = output;
            }
            if (!dxCommon->Recorder().Start(options)) {
                PostQuitMessage(2);
                return;
            }
            comparisonRecordingStarted_ = true;
        }
        if (cinematic != "arrival" && cinematic != "arrival_transition" && cinematic != "title" &&
            cinematic != "headlamp" && cinematic != "occlusion" && cinematic != "expedition" &&
            cinematic != "placement" && elapsed >= 1 && !triggered) {
            BeginGameOver(cinematic == "fall" || cinematic == "retry");
            triggered = true;
        }
        // 再挑戦撮影は通常の決定入力を送り、暗転・リスポーン・開幕までを通す。
        if (cinematic == "retry") {
            InputTestPlayback::Advance(
                *input, 0, 0, elapsed > 5.0f ? std::initializer_list<BYTE>{DIK_RETURN} : std::initializer_list<BYTE>{});
        }
        if (elapsed >= (cinematic == "arrival_transition" ? 10.0f : 8.0f)) {
            if (dxCommon->Recorder().IsRecording()) {
                dxCommon->Recorder().Stop();
            }
            if (!dxCommon->Recorder().IsBusy()) {
                bool ok = true;
                if (cinematic == "retry") {
                    ok = gameOver_ && !gameOver_->IsActive() && player_ && player_->IsGrounded();
                    std::ofstream("../generated/cinematic-review/retry.json")
                        << "{\"success\":" << (ok ? "true" : "false") << "}";
                }
                if (cinematic == "arrival_transition") {
                    const auto p = player_->GetPosition(), spawn = startIntro_->GetSpawnPosition();
                    const bool landed = std::abs(p.x - spawn.x) < .01f && std::abs(p.y - spawn.y) < .01f &&
                                        std::abs(p.z - spawn.z) < .01f;
                    ok = framingOk && trackedFrames > 60 && landed;
                    std::ofstream("../generated/cinematic-review/arrival-transition-check.json")
                        << "{\"success\":" << (ok ? "true" : "false")
                        << ",\"outgoingCameraPerturbed\":true,\"trackedFrames\":" << trackedFrames
                        << ",\"maxNdcX\":" << maxNdcX << ",\"maxNdcY\":" << maxNdcY
                        << ",\"landedAtSpawn\":" << (landed ? "true" : "false") << ",\"spawnY\":" << spawn.y << "}";
                }
                PostQuitMessage(ok ? 0 : 3);
            }
        }
        return;
    }
    UpdateDioramaCapture();
    auto &recorder = dxCommon->Recorder();
    const bool canUndo = (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace) &&
                         !(gameOver_ && gameOver_->IsActive()) && !(startIntro_ && startIntro_->BlocksInput()) &&
                         !isGamePaused_ && !isGoalReached_ && (!blockInventoryUI_ || !blockInventoryUI_->IsActive()) &&
                         !comparisonActive_ && (!stageRenderer_ || !stageRenderer_->IsTurning());
    if (canUndo && player_) {
        blockPlacementController_.SetPlayerPosition(player_->GetPosition());
        if (input->TriggerKey(DIK_Z) || input->TriggerControllerButton(XINPUT_GAMEPAD_BACK)) {
            const bool restored = blockPlacementController_.TryUndo();
            buildStatus_ = restored ? 4 : PlacementStatus(blockPlacementController_.LastReason());
            placementFeedbackUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }
    }
    if (input->TriggerKey(DIK_F8)) {
        if (recorder.IsRecording()) {
            recorder.Stop();
        } else if (!recorder.IsBusy()) {
            recorder.Start(FrameRecorder::Options{});
        }
    }
    if (input->TriggerKey(DIK_F9)) {
        showRecorder_ = !showRecorder_;
    }
    if (input->TriggerKey(DIK_F7) && !comparisonActive_) {
        BeginBuildTrial();
    }
    if (input->TriggerKey(DIK_F6) && !comparisonActive_) {
        buildTrial_ = false;
        BeginFogTrial();
    }
    if (fogTrial_ && !comparisonActive_ && input->TriggerKey(DIK_F4)) {
        fogExplorer_.SetMode((fogExplorer_.Mode() + 1) % 3);
    }
    if (showRecorder_) {
        recorder.DrawImGui();
    }
    // 実際のプレイヤー物理・回収・ゴール制御を通す統合確認。比較動画とは分離する。
    if (trialVerification_) {
        ++verifyFrame_;
        if (verifyFrame_ == 60) {
            verifyGround_ = player_->IsGrounded() && std::abs(player_->GetPosition().y - .5f) < .15f;
            fogExplorer_.TryScan();
        }
        if (verifyFrame_ == 90) {
            verifyScan_ = fogExplorer_.Strength() > .8f;
            isGamePaused_ = true;
            verifyCooldown_ = fogExplorer_.Cooldown();
        }
        if (verifyFrame_ == 110) {
            verifyPause_ = std::abs(verifyCooldown_ - fogExplorer_.Cooldown()) < .001f;
            isGamePaused_ = false;
        }
        if (verifyFrame_ == 150) {
            player_->SetPosition({22, .5f, 54});
        }
        if (verifyFrame_ == 152) {
            verifyLock_ = isGoalBlocked_ && !isGoalReached_;
            player_->SetPosition({22, .5f, 10});
        }
        if (verifyFrame_ == 180) {
            player_->SetPosition({8, .5f, 27});
        }
        if (verifyFrame_ == 182) {
            verifyPickup_ = bubblePickupController_.AreAllPickupsCollected();
        }
        if (verifyFrame_ == 210) {
            player_->SetPosition({22, .5f, 54});
        }
        if (verifyFrame_ == 212) {
            std::filesystem::create_directories("../generated/PR1_01");
            std::ofstream report("../generated/PR1_01/gameplay-verification.json");
            report << std::boolalpha << "{\"grounded\":" << verifyGround_ << ",\"scan\":" << verifyScan_
                   << ",\"pauseFreezesCooldown\":" << verifyPause_ << ",\"goalLockedBeforePickup\":" << verifyLock_
                   << ",\"pickupCollected\":" << verifyPickup_ << ",\"goalReachedAfterPickup\":" << isGoalReached_
                   << "}";
            PostQuitMessage(
                verifyGround_ && verifyScan_ && verifyPause_ && verifyLock_ && verifyPickup_ && isGoalReached_ ? 0 : 3);
        }
    }
#if defined(USE_IMGUI) && !defined(NDEBUG)
    if (fogTrial_ && showRecorder_) {
        ImGui::Begin("Exploration Fog");
        ImGui::Text("F4: method %d / G: scan / F6: reset trial", fogExplorer_.Mode());
        ImGui::Text("Scan cooldown %.1fs / strength %.2f", fogExplorer_.Cooldown(), fogExplorer_.Strength());
        ImGui::End();
    }
#endif
}
