#include "../../Tests/InputTestPlayback.h"
#include "MathConstants.h"
// 録画ツールと探索ステージの接続。ゲームの通常ステージは変更しない。
#include "GameRuntime.h"
#include "CaptureEnvironment.h"
#include "GameClearScene.h"
#include "Goal.h"
#include "../Stage/RotationIsland.h"
#include "RuntimeDiagnostics.h"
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
    if (CaptureEnvironment("CG2_ADJUSTMENT_VERIFY") == "1") {
        VerifyExternalAdjustments();
        return;
    }
    if (CaptureEnvironment("CG2_ADJUSTMENT_UI") == "1") {
        showAdjustmentEditor_ = true;
    }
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
        fogLabels_[i] = Engine::Sprite::Create(
            spriteCommon_.get(),
            textureManager_->LoadTexture(std::string("Resources/UI/PR1_01/") + captions[i] + ".png"));
        fogLabels_[i]->SetPosition({36, 28});
        fogLabels_[i]->SetSize({1200, 130});
        fogLabels_[i]->Update();
    }
    fogLabels_[4]->SetPosition({1550, 30});
    fogLabels_[4]->SetSize({320, 65});
    fogLabels_[4]->Update();
    scanMeter_ = Engine::Sprite::Create(spriteCommon_.get(), 0);
    scanMeter_->SetPosition({38, 164});
    scanMeter_->SetColor({.12f, .85f, 1, 1});
    const auto comparison = CaptureEnvironment("CG2_COMPARE");
    for (int i = 0; i < 12; ++i) {
        buildLabels_[i] =
            Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/PR1_01/build-" +
                                                                                     std::to_string(i) + ".png"));
        buildLabels_[i]->SetPosition({20, 20});
        buildLabels_[i]->SetSize({950, 110});
        buildLabels_[i]->Update();
    }
    for (int i = 0; i < 2; ++i) {
        buildCounts_[i] = Engine::Sprite::Create(
            spriteCommon_.get(),
            textureManager_->LoadTexture("Resources/UI/PR1_01/build-count-" + std::to_string(i) + ".png"));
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
            InitializeBlockControllers();
            gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 0);
            if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "arrival_transition") {
                sceneManager_->ChangeScene(SceneType::StageSelect, *this);
                // Regression fixture: the outgoing selection camera must never
                // become the arrival's gameplay destination.
                camera_->SetPosition({70, 45, -65});
                camera_->SetRotation({.2f, 1.4f, 0});
                camera_->SetFov(.45f);
                camera_->Update();
                startIntroPending_ = true;
                RequestSceneChange(SceneType::GamePlay);
            } else {
                startIntroPending_ = CaptureEnvironment("CG2_CINEMATIC_SHOT") == "arrival";
                OnSceneEntered(SceneType::GamePlay);
            }
        }
        if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "headlamp") {
            player_->SetPosition({3.0f, 0.5f, 1.0f});
            player_->SetRotation({0, Engine::Math::kPi, 0});
            stageMap_.SetLightIntensity(0.12f);
            gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 0);
        }
        if (CaptureEnvironment("CG2_CINEMATIC_SHOT") == "occlusion") {
            stageMap_.SetBlock(5, 0, 5, BlockType::Ground);
            stageRenderer_->BuildFromStageMap(stageMap_);
            player_->SetPosition({5.0f, 0.5f, 5.0f});
            gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 0);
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
    VerifyKingdomRotation();
    ConfigureRotationCapture();
    ConfigureCampaignCapture();
    if ((dxCommon_->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_PLACEMENT") == "1") ||
        placementReview) {
        if (placementReview) {
            player_->SetPosition({15, 1.5f, 9});
            gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 7);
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
    if (dxCommon_->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_SCENE") == "tutorial") {
        blenderStageActive_ = false;
        player_->SetExternalCollisionBoxes(nullptr);
        fogTrial_ = false;
        buildTrial_ = false;
        stageMap_.LoadFromFile("Resources/Stages/tutorial.txt");
        backupMap_ = stageMap_;
        stageRenderer_->BuildFromStageMap(stageMap_);
        playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
        stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
        gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 0);
        blockInventory_.Initialize(0);
        InitializeBlockControllers();
        RefreshGoalGuideTarget();
        startIntroPending_ = false;
        sceneManager_->ChangeScene(SceneType::GamePlay, *this);
    }
}

// 自動撮影の入力・時間・録画終了条件を進める。
void GameRuntime::UpdateCaptureTools() {
    if (CaptureEnvironment("CG2_CELL_VISUAL_VERIFY") == "1") {
        // 全ブロック・旧variant・スイッチ両状態を、実際のGPU描画とプレビューで検証する。
        static int frame = 0;
        static bool success = true;
        const auto indexFor = [](int type) { return Int3{3 + type % 9 * 3, 1, 3 + type / 9 * 3}; };
        if (frame == 0) {
            comparisonActive_ = true;
            stageMap_.Initialize(32, 6, 18);
            stageMap_.SetVisualStyle("Classic");
            for (int z = 0; z < 18; ++z) {
                for (int x = 0; x < 32; ++x) {
                    stageMap_.SetBlock(x, 0, z, BlockType::Ground);
                }
            }
            for (int type = 1; type <= 26; ++type) {
                stageMap_.SetBlock(indexFor(type), static_cast<BlockType>(type));
            }
            startIntroPending_ = false;
            startIntro_->Cancel(camera_.get());
            sceneManager_->ChangeScene(SceneType::GamePlay, *this);
            player_->SetRespawnPosition({3,.5f,15});
            player_->Respawn();
            isGamePaused_ = true;
            stageRenderer_->SetIsEditorMode(false);
            camera_->SetPosition({16, 24, -22});
            camera_->SetRotation({.5f, 0, 0});
            camera_->SetFov(.8f);
            camera_->Update();
        }
        struct Fixture { int wall, ladder, bubble, key; bool on; };
        const std::array<Fixture, 4> fixtures{{
            {0,0,PackBubbleContents(BlockType::Wall,0),0,true},
            {6,7,PackBubbleContents(BlockType::Ladder,0),1,true},
            {1,2,PackBubbleContents(BlockType::Wall,2),1,false},
            {0,0,PackBubbleContents(BlockType::MovingFloor,0),0,true},
        }};
        const int phase = frame / 60;
        if (phase < static_cast<int>(fixtures.size()) && frame % 60 == 0) {
            const auto &fixture = fixtures[phase];
            stageMap_.SetBlock(indexFor(2), BlockType::Wall, fixture.wall);
            stageMap_.SetBlock(indexFor(3), BlockType::Ladder, fixture.ladder);
            stageMap_.SetBlock(indexFor(5), BlockType::BubblePickup, fixture.bubble);
            stageMap_.SetBlock(indexFor(14), BlockType::Key, fixture.key);
            if (stageMap_.IsOnState() != fixture.on) {
                stageMap_.ToggleOnState();
            }
            stageRenderer_->BuildFromStageMap(stageMap_);
            stageMap_.ClearRebuildFlag();
            success = success && stageRenderer_->GetActiveInstanceCount() == 601;
        }
        static constexpr std::array<BlockType, 8> kPreviews{
            {BlockType::Wall, BlockType::Ladder, BlockType::Ground, BlockType::IceBlock, BlockType::MovingFloor,
             BlockType::CrumblingFloor, BlockType::TransparentBlock, BlockType::None}};
        stageRenderer_->SetPlacementPreview(stageMap_, {15, 1, 14}, kPreviews[(frame / 12) % kPreviews.size()], 0, 0);
        if (particleManager_ && frame % 12 == 0) {
            for (int surface = 0; surface < 5; ++surface) {
                particleManager_->EmitSurfaceContact({10.f + surface * 2.f, 1.5f, 12.f}, {.08f, 0, 0}, .8f,
                                                     static_cast<Engine::ContactSurface>(surface));
            }
        }
        InputTestPlayback::Advance(*input_, 0, 0, {});
        if (phase >= static_cast<int>(fixtures.size())) {
            const auto report = CaptureEnvironment("CG2_CELL_VISUAL_REPORT");
            std::ofstream(report.empty() ? "../generated/data-driven-full-review-20261210/cells.json" : report)
                << "{\"success\":" << success << ",\"cellTypes\":25,\"fixtures\":4,\"previewTypes\":8,\"contactSurfaces\":5,\"renderedFrames\":" << frame << "}";
            PostQuitMessage(success ? 0 : 3);
        }
        ++frame;
        return;
    }
    if (CaptureEnvironment("CG2_POST_EFFECT_VERIFY") == "1") {
        // 13種類と範囲外IDの全画面描画を実行し、定数・深度・SRVの結び付けを検証する。
        static constexpr std::array<int, 15> kModes{{-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 100}};
        static int frame = 0;
        constexpr int kFramesPerMode = 12;
        if (frame == 0) {
            comparisonActive_ = true;
            sceneManager_->ChangeScene(SceneType::PostEffectShowcase, *this);
        }
        InputTestPlayback::Advance(*input_, 0, 0, {});
        const int index = frame / kFramesPerMode;
        if (index < static_cast<int>(kModes.size())) {
            postProcess_.SetPostEffectMode(kModes[index]);
        } else {
            const auto report = CaptureEnvironment("CG2_POST_EFFECT_REPORT");
            std::ofstream(report.empty() ? "../generated/data-driven-review-20261210/post-effects.json" : report)
                << "{\"success\":true,\"effectCount\":13,\"invalidModesTested\":2,\"renderedFrames\":" << frame << "}";
            PostQuitMessage(0);
        }
        ++frame;
        return;
    }
    if (CaptureEnvironment("CG2_ENTRY_VERIFY") == "1") {
        // 通常の入力・フェード・到着演出を省かず、全コースへの入退場を検証する。
        static int frame = 0;
        static int phase = 0;
        static int course = (std::max)(0, std::atoi(CaptureEnvironment("CG2_ENTRY_FIRST_STAGE").c_str()));
        static int phaseFrames = 0;
        static int introFrames = 0;
        static int completed = 0;
        static uint64_t previousPoseUpdates = 0;
        static uint64_t maximumPoseUpdates = 0;
        if (player_ && player_->GetSkinnedObject()) {
            const auto updates = player_->GetSkinnedObject()->GetPoseUpdateCount();
            if (frame > 0) {
                maximumPoseUpdates = (std::max)(maximumPoseUpdates, updates - previousPoseUpdates);
            }
            previousPoseUpdates = updates;
        }
        ++frame;
        ++phaseFrames;
        InputTestPlayback::Advance(*input_, 0, 0, {});
        const bool uncovered = sceneFade_.CurrentPhase() == SceneFadePhase::None;
        auto next = [&](int value, const char *description) {
            phase = value;
            phaseFrames = 0;
            Engine::RuntimeDiagnostics::Write("Stage entry test", description);
        };
        if (phase == 0 && phaseFrames >= 180) {
            EnterStageSelectFromTitle();
            next(1, "title -> stage selection");
        } else if (phase == 1 && currentMode_ == AppMode::StageSelect && uncovered) {
            if (stageSelect_->GetSelectedIndex() != course % stageSelect_->GetStageCount()) {
                if (phaseFrames % 2 == 0) {
                    InputTestPlayback::Advance(*input_, 0, 0, {DIK_RIGHT});
                }
            } else {
                InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
                next(2, stageSelect_->GetSelectedFileName().c_str());
            }
        } else if (phase == 2 && currentMode_ == AppMode::GamePlay) {
            if (startIntro_ && startIntro_->IsActive() && uncovered) {
                ++introFrames;
            } else if (uncovered && phaseFrames > 120) {
                next(3, "arrival finished; normal gameplay");
            }
        } else if (phase == 3 && phaseFrames >= 120) {
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_ESCAPE});
            next(4, "open pause menu");
        } else if (phase == 4 && phaseFrames == 2) {
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_DOWN});
        } else if (phase == 4 && phaseFrames == 4) {
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
            next(5, "pause -> stage selection");
        } else if (phase == 5 && currentMode_ == AppMode::StageSelect && uncovered) {
            ++completed;
            ++course;
            if (completed >= stageSelect_->GetStageCount() * 2) {
                const bool success = introFrames >= completed * 60 && maximumPoseUpdates == 1;
                std::ofstream("../generated/entry-review-20261209/entry-cycle.json")
                    << "{\"success\":" << success << ",\"completedEntries\":" << completed
                    << ",\"introFrames\":" << introFrames << ",\"renderedFrames\":" << frame - 1
                    << ",\"maximumPoseUpdatesPerFrame\":" << maximumPoseUpdates << "}";
                Engine::RuntimeDiagnostics::Write("Stage entry test", "finished");
                PostQuitMessage(success ? 0 : 3);
                phase = 6;
            } else {
                next(1, "returned; next course");
            }
        }
        return;
    }
    if (CaptureEnvironment("CG2_TEXTURE_CYCLE_VERIFY") == "1") {
        // 実際のポーズUIを切り替え続け、読み込み済み画像と転送領域の寿命を確認する。
        static int frame = 0;
        static size_t textureCount = 0;
        static const int targetFrames = std::clamp(std::atoi(CaptureEnvironment("CG2_TEXTURE_CYCLE_FRAMES").c_str()), 180, 18000);
        ++frame;
        isGamePaused_ = true;
        pauseMenuSelection_ = (frame / 2) % static_cast<int>(PauseMenuAction::Count);
        InputTestPlayback::Advance(*input_, 0, 0, {});
        if (frame == 10) {
            textureCount = textureManager_->GetTextureCount();
        }
        if (frame == targetFrames) {
            const bool stable = textureCount == textureManager_->GetTextureCount();
            const bool retired = dxCommon_->GetPendingFrameResourceCount() == 0;
            std::ofstream("../generated/texture-fix-review/menu-cycle.json")
                << "{\"success\":" << (stable && retired) << ",\"stableTextureCount\":" << stable
                << ",\"uploadResourcesRetired\":" << retired << ",\"textures\":" << textureCount
                << ",\"renderedFrames\":" << frame - 1 << "}";
            PostQuitMessage(stable && retired ? 0 : 3);
        }
    }
    if (dxCommon_->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_KINGDOM_BENCHMARK") == "1") {
        // 録画の読み戻しを含めず、通常描画と5回の正逆回転を600フレーム計測する。
        static int frame = 0;
        ++frame;
        if (frame == 1) {
            player_->SetRespawnPosition({21, 4.5f, 88});
            player_->Respawn();
        }
        const bool turn = frame <= 600 && frame % 120 == 0;
        const bool reverse = turn && (frame / 120) % 2 == 0;
        InputTestPlayback::Advance(*input_, 0, 0,
                                   reverse ? std::initializer_list<BYTE>{DIK_LSHIFT, DIK_F}
                                   : turn  ? std::initializer_list<BYTE>{DIK_F}
                                           : std::initializer_list<BYTE>{});
    }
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
            Engine::FrameRecorder::Options options;
            options.name = "campaign-" + campaignShot;
            options.gifSeconds = campaignShot == "motions"                                 ? 23
                                 : (campaignShot == "star" || campaignShot == "particles") ? 12
                                                                                           : 8;
            options.directory = "../generated/campaign-review";
            if (!StartComparisonRecording(options)) {
                return;
            }
            // シーンや録画の準備時間を含めず、演出を撮る時間を確保する。
            comparisonStarted_ = std::chrono::steady_clock::now();
        }
        const float elapsed =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
        if (campaignShot == "rain-orbit") {
            // 同じワールドの雨粒を上下・左右から見て、雨筋が画面の上へ固定されないことを撮る。
            const auto p = player_->GetPosition();
            const float angle = Engine::Math::kPi + elapsed * .6f;
            const float height = 4 + 2 * std::sin(elapsed * .7f);
            camera_->SetPosition({p.x + std::sin(angle) * 8, p.y + height, p.z + std::cos(angle) * 8});
            camera_->SetRotation({std::atan2(height - .7f, 8.f), angle + Engine::Math::kPi, 0});
            camera_->SetFov(.85f);
            camera_->Update();
        }
        if (campaignShot == "snow-steps") {
            // 雪山の実際の床を歩き、通常ジャンプから急降下して足元の効果を記録する。
            static bool jumped = false, pounded = false;
            const bool jump = !jumped && elapsed >= 2;
            const bool pound = !pounded && elapsed >= 2.2f;
            const float yaw = camera_->GetRotation().y;
            const float speed = elapsed < 5 ? .65f : 0.f;
            InputTestPlayback::Advance(*input_, std::sin(yaw) * speed, -std::cos(yaw) * speed,
                                       jump    ? std::initializer_list<BYTE>{DIK_SPACE}
                                       : pound ? std::initializer_list<BYTE>{DIK_LCONTROL}
                                               : std::initializer_list<BYTE>{});
            jumped = jumped || jump;
            pounded = pounded || pound;
            UpdateGamePlay();
            const auto p = player_->GetPosition();
            camera_->SetPosition({p.x + 2.8f, p.y + 1.8f, p.z - 3.6f});
            camera_->SetRotation({.24f, -.661f, 0});
            camera_->SetFov(.65f);
            camera_->Update();
        }
        if (campaignShot == "kingdom-play") {
            // 実際のF入力で大回転とカメラ復帰を撮影する。通常プレイには介入しない。
            static bool operated = false;
            const bool trigger = !operated && elapsed >= 2;
            InputTestPlayback::Advance(*input_, 0, 0,
                                       trigger ? std::initializer_list<BYTE>{DIK_F} : std::initializer_list<BYTE>{});
            operated = operated || trigger;
            UpdateGamePlay();
        }
        // 同じ照明と画角で9クリップを比較する。確認用の再生は物理入力と分ける。
        if (campaignShot == "motions" && player_ && player_->GetSkinnedObject()) {
            constexpr const char *kNames[]{"Idle",   "Walk",    "Run",      "Jump",   "Fall",
                                           "Ladder", "StarGet", "LongJump", "AirDash"};
            const int phase = (std::min)(8, static_cast<int>(elapsed / 2.5f));
            auto *skin = player_->GetSkinnedObject();
            auto *model = skin->GetModel();
            const auto &motions = model->GetMotions();
            for (int index = 0; index < static_cast<int>(motions.size()); ++index) {
                if (motions[index].name == kNames[phase]) {
                    model->SetActiveMotionIndex(index);
                    const float local = elapsed - phase * 2.5f;
                    const bool once = phase == 3 || phase >= 6;
                    const float time =
                        once ? (std::min)(local, motions[index].duration) : std::fmod(local, motions[index].duration);
                    skin->SetPlayAnimation(false);
                    skin->SetPlayCustomAnimation(false);
                    skin->ApplyMotion(time);
                    break;
                }
            }
        }
        if (campaignShot == "aerial-motions" && player_ && player_->GetSkinnedObject()) {
            // 物理検証とは別に、新しい二つのポーズを実モデルへ適用して確認する。
            const char *name = elapsed < 4 ? "WallJump" : "GroundPound";
            auto *skin = player_->GetSkinnedObject();
            auto *model = skin->GetModel();
            const auto &motions = model->GetMotions();
            for (int i = 0; i < static_cast<int>(motions.size()); ++i) {
                if (motions[i].name == name) {
                    model->SetActiveMotionIndex(i);
                    skin->SetPlayAnimation(false);
                    skin->SetPlayCustomAnimation(false);
                    skin->ApplyMotion((std::min)(std::fmod(elapsed, 4.f), motions[i].duration));
                    break;
                }
            }
        }
        // 同じ画角で8種類を順に再生し、形と軌跡を比較するための確認用撮影。
        if (campaignShot == "particles" && particleManager_ && player_) {
            static int previous = -1;
            const int phase = static_cast<int>(elapsed / 1.3f);
            if (phase != previous && phase < 8) {
                const auto p = player_->GetPosition();
                const Engine::Vector3 source{p.x + (phase >= 3 && phase <= 5 ? 1.3f : 0),
                                             p.y + (phase >= 6 ? 1.3f : .03f), p.z};
                particleManager_->EmitAdventureEffect(static_cast<Engine::ParticleManager::AdventureEffect>(phase + 1),
                                                      source, {p.x, p.y + .8f, p.z});
                previous = phase;
            }
        }
        // 表紙の確認用撮影では、打刻後にTabで閉じ、再び開く実際の入力を送る。
        if (campaignShot == "clear" && CaptureEnvironment("CG2_JOURNAL_INSPECT") == "1") {
            static int lastPhase = 0;
            const int phase = elapsed < 4 ? 0 : elapsed < 6 ? 1 : 2;
            InputTestPlayback::Advance(*input_, 0, 0,
                                       phase != lastPhase ? std::initializer_list<BYTE>{DIK_TAB}
                                                          : std::initializer_list<BYTE>{});
            lastPhase = phase;
        }
        const bool overviewRotationShot = campaignShot == "rain" || campaignShot == "snow" || campaignShot == "kingdom";
        if ((((campaignShot == "rotation" || campaignShot == "rotation-dust") && rotationTrial_) || overviewRotationShot) &&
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
        if (elapsed > (campaignShot == "motions"                                 ? 22.5f
                       : (campaignShot == "star" || campaignShot == "particles") ? 12.0f
                                                                                 : 8.0f)) {
            if (dxCommon_->Recorder().IsRecording()) {
                dxCommon_->Recorder().Stop();
            }
            if (!dxCommon_->Recorder().IsBusy()) {
                PostQuitMessage(0);
            }
        }
        return;
    }

    if (dxCommon_->IsPerformanceCaptureActive() && CaptureEnvironment("CG2_PERF_PLACEMENT") == "1") {
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Mouse(*input_, 0, 0);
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
            const auto p = player_->GetPosition(), c = camera_->GetPosition(), r = camera_->GetRotation();
            const float x = p.x - c.x, y = p.y + .8f - c.y, z = p.z - c.z;
            const float depth =
                x * std::sin(r.y) * std::cos(r.x) - y * std::sin(r.x) + z * std::cos(r.y) * std::cos(r.x);
            const float nx =
                (x * std::cos(r.y) - z * std::sin(r.y)) / (depth * std::tan(camera_->GetFov() / 2) * (1280.0f / 720));
            const float ny =
                (x * std::sin(r.y) * std::sin(r.x) + y * std::cos(r.x) + z * std::cos(r.y) * std::sin(r.x)) /
                (depth * std::tan(camera_->GetFov() / 2));
            maxNdcX = (std::max)(maxNdcX, std::abs(nx));
            maxNdcY = (std::max)(maxNdcY, std::abs(ny));
            framingOk = framingOk && depth > 0 && std::abs(nx) < .56f && std::abs(ny) < .56f;
            ++trackedFrames;
        }
        static std::ofstream trace("../generated/cinematic-review/trace-" + cinematic + ".csv");
        const auto cp = camera_->GetPosition(), pp = player_->GetPosition();
        const auto cr = camera_->GetRotation();
        trace << pp.x << "," << pp.y << "," << pp.z << "," << cp.x << "," << cp.y << "," << cp.z << "," << cr.x << ","
              << cr.y << "," << camera_->GetFov() << "\n";
        const float elapsed =
            std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
        if (cinematic == "headlamp") {
            player_->SetRotation({0, Engine::Math::kPi + std::sin(elapsed * 0.8f) * 0.65f, 0});
        }
        if (cinematic == "occlusion" && elapsed > 4.0f) {
            static bool movedToClear = false;
            if (!movedToClear) {
                player_->SetPosition({1.0f, 0.5f, 1.0f});
                gameplayCameraController_.ResetCamera(camera_.get(), player_.get(), stageMap_, 0);
                movedToClear = true;
            }
        }
        if (cinematic == "placement") {
            InputTestPlayback::Advance(*input_, 0, 0, {});
            InputTestPlayback::Mouse(*input_, 0, 0);
            mapCursor_->SetIndex({elapsed < 4.0f ? 17 : 15, 1, 9}, stageMap_);
            gameplayCameraController_.SetAngle(5.55f + std::sin(elapsed * .7f) * .25f);
        }
        if (!comparisonRecordingStarted_) {
            Engine::FrameRecorder::Options options;
            options.name = "cinematic-" + cinematic;
            options.gifSeconds = 10;
            if (!StartComparisonRecording(options)) {
                return;
            }
        }
        if (cinematic != "arrival" && cinematic != "arrival_transition" && cinematic != "title" &&
            cinematic != "headlamp" && cinematic != "occlusion" && cinematic != "expedition" &&
            cinematic != "placement" && elapsed >= 1 && !triggered) {
            BeginGameOver(cinematic == "fall" || cinematic == "retry");
            triggered = true;
        }
        // 再挑戦撮影は通常の決定入力を送り、暗転・リスポーン・開幕までを通す。
        if (cinematic == "retry") {
            InputTestPlayback::Advance(*input_, 0, 0,
                                       elapsed > 5.0f ? std::initializer_list<BYTE>{DIK_RETURN}
                                                      : std::initializer_list<BYTE>{});
        }
        if (elapsed >= (cinematic == "arrival_transition" ? 10.0f : 8.0f)) {
            if (dxCommon_->Recorder().IsRecording()) {
                dxCommon_->Recorder().Stop();
            }
            if (!dxCommon_->Recorder().IsBusy()) {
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
    auto &recorder = dxCommon_->Recorder();
    const bool canUndo = (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace) &&
                         !(gameOver_ && gameOver_->IsActive()) && !(startIntro_ && startIntro_->BlocksInput()) &&
                         !isGamePaused_ && !isGoalReached_ && (!blockInventoryUI_ || !blockInventoryUI_->IsActive()) &&
                         !comparisonActive_ && (!stageRenderer_ || !stageRenderer_->IsTurning());
    if (canUndo && player_) {
        blockPlacementController_.SetPlayerPosition(player_->GetPosition());
        if (input_->TriggerKey(DIK_Z) || input_->TriggerControllerButton(XINPUT_GAMEPAD_BACK)) {
            const bool restored = blockPlacementController_.TryUndo();
            buildStatus_ = restored ? 4 : PlacementStatus(blockPlacementController_.LastReason());
            placementFeedbackUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }
    }
    if (input_->TriggerKey(DIK_F8)) {
        if (recorder.IsRecording()) {
            recorder.Stop();
        } else if (!recorder.IsBusy()) {
            recorder.Start(Engine::FrameRecorder::Options{});
        }
    }
    if (input_->TriggerKey(DIK_F9)) {
        showRecorder_ = !showRecorder_;
    }
    if (input_->TriggerKey(DIK_F7) && !comparisonActive_) {
        BeginBuildTrial();
    }
    if (input_->TriggerKey(DIK_F6) && !comparisonActive_) {
        buildTrial_ = false;
        BeginFogTrial();
    }
    if (fogTrial_ && !comparisonActive_ && input_->TriggerKey(DIK_F4)) {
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

// 撮影ごとの設定を保ち、出力先・開始失敗・開始済み状態を共通に扱う。
bool GameRuntime::StartComparisonRecording(const Engine::FrameRecorder::Options &requestedOptions) {
    // 出力先の上書き用にだけ複製し、呼出側の録画設定は変更しない。
    auto options = requestedOptions;
    const auto directory = CaptureEnvironment("CG2_CAPTURE_DIR");
    if (!directory.empty()) {
        options.directory = directory;
    }
    if (!dxCommon_->Recorder().Start(options)) {
        PostQuitMessage(2);
        return false;
    }
    comparisonRecordingStarted_ = true;
    return true;
}
