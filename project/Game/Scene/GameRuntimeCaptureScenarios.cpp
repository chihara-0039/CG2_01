#include "../../Tests/InputTestPlayback.h"
#include "../../Tests/TextureFailureChecks.h"
#include "GameRuntime.h"
#include "CaptureEnvironment.h"
#include "GameClearScene.h"
#include "Goal.h"
#include "../Stage/RotationIsland.h"
#include <algorithm>
#include <cmath>
#include <fstream>

// 探索の撮影・検証用に、ステージと操作状態を初期化する。
void GameRuntime::ConfigureExpeditionCapture(bool expeditionReview, bool placementReview) {

    blenderStageActive_ = false;
    player_->SetExternalCollisionBoxes(nullptr);
    fogTrial_ = false;
    buildTrial_ = false;
    stageMap_.LoadFromFile("Resources/Stages/expeditionGrandTour.txt");
    backupMap_ = stageMap_;
    stageRenderer_->BuildFromStageMap(stageMap_);
    playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
    stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
    blockInventory_.Initialize(0);
    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    stageSelect_->Initialize(object3dCommon.get(), input.get(), 3);
    gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 7);
    RefreshGoalGuideTarget();
    startIntroPending_ = !expeditionReview && !placementReview && !dxCommon->IsPerformanceCaptureActive();
    sceneManager_->ChangeScene(SceneType::GamePlay, *this);
    if (CaptureEnvironment("CG2_TEXTURE_FAILURE_VERIFY") == "1") {
        const bool success = VerifyTextureFailureProtection(*textureManager, *dxCommon);
        PostQuitMessage(success ? 0 : 3);
        return;
    }
    VerifyExpeditionPhysics();
    VerifyPlayerMotions();
    VerifyPlacementKeys();
#ifdef USE_IMGUI
    // 実際のWin32入力イベントが、表示用の座標と一致することを確認する。
    VerifyImGuiInput();
#endif
    VerifyEditorKeys();
    VerifyBubblePickups();
    VerifyStageSession();
    VerifyPlacementCamera();
    VerifyExpeditionFlow();
    if (expeditionReview) {
        for (int slot = 1; slot <= 5; ++slot) {
            blockInventory_.AddBlock(BlockType::Wall, 1, slot);
        }
        blockInventoryUI_->ToggleOpen();
    }
}

// 回転ステージの撮影と安全性確認に必要な状態を準備する。
void GameRuntime::ConfigureRotationCapture() {
    if (CaptureEnvironment("CG2_ROTATION") == "1") {
        rotationTrial_ = true;
        blenderStageActive_ = false;
        fogTrial_ = false;
        buildTrial_ = false;
        const auto rotationCourse = CaptureEnvironment("CG2_ROTATION_COURSE");
        rotationResultPage_ = rotationCourse == "citadel"  ? 7
                              : rotationCourse == "kingdom" ? 1
                              : rotationCourse == "harbor" ? 0
                              : rotationCourse == "rain"   ? 2
                              : rotationCourse == "snow"   ? 3
                              : rotationCourse == "bridge" ? 5
                              : rotationCourse == "relay"  ? 6
                                                           : 4;
        const std::string rotationFile = rotationCourse == "citadel"  ? "rotationCitadel.txt"
                                         : rotationCourse == "kingdom" ? "rotationKingdom.txt"
                                         : rotationCourse == "harbor" ? "rotationHarbor.txt"
                                         : rotationCourse == "rain"   ? "rainwaterSanctuary.txt"
                                         : rotationCourse == "snow"   ? "snowlightSummit.txt"
                                         : rotationCourse == "relay"  ? "rotationRelay.txt"
                                         : rotationCourse == "bridge" ? "rotationBridge.txt"
                                                                      : "rotationTrial.txt";
        stageMap_.LoadFromFile("Resources/Stages/" + rotationFile);
        if (stageMap_.GetRotationRegions().empty()) {
            stageMap_.AddRotationRegion(RotationIsland::legacy);
        }
        backupMap_ = stageMap_;
        stageRenderer_->BuildFromStageMap(stageMap_);
        playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
        stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
        blockInventory_.Initialize(0);
        blockInventoryUI_->ResetForStage();
        blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
        blockPlacementController_.SetRotationIsland(true);
        bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
        stageSelect_->Initialize(object3dCommon.get(), input.get(), rotationResultPage_ < 4 ? rotationResultPage_ : 0);
        RefreshGoalGuideTarget();
        startIntroPending_ = !dxCommon->IsPerformanceCaptureActive();
        sceneManager_->ChangeScene(SceneType::GamePlay, *this);
        objectiveGuideSprite_->SetTexture(textureManager->LoadTexture(
            "Resources/UI/campaign/rotation-" +
            std::string(rotationCourse == "bridge" || rotationCourse == "relay" ? rotationCourse : "trial") + ".png"));
        objectiveGuideSprite_->SetPosition({24, 24});
        objectiveGuideSprite_->SetSize({1000, 110});
        tutorialSprite_->SetTexture(textureManager->LoadTexture("Resources/UI/campaign/rotation-minimal.png"));
        controllerTutorialSprite_->SetTexture(
            textureManager->LoadTexture("Resources/UI/campaign/rotation-minimal.png"));
        if (rotationCourse == "harbor" || rotationCourse == "citadel" || rotationCourse == "kingdom") {
            objectiveGuideSprite_->SetTexture(
                textureManager->LoadTexture(rotationCourse != "harbor" ? "Resources/UI/campaign/objective-1.png"
                                                                        : "Resources/UI/campaign/objective-0.png"));
            objectiveGuideSprite_->SetSize({960, 72});
            tutorialSprite_->SetTexture(textureManager->LoadTexture("Resources/UI/campaign/rotation-play.png"));
            controllerTutorialSprite_->SetTexture(
                textureManager->LoadTexture("Resources/UI/campaign/rotation-play-pad.png"));
        }
        objectiveGuideActive_ = true;
        objectiveGuideStartedAt_ = std::chrono::steady_clock::now();
        if (CaptureEnvironment("CG2_ROTATION_COURSE_VERIFY") == "1") {
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            bool ok = true;
            const auto effectCalls = std::make_shared<int>(0);
            stageRenderer_->SetTurnFeedback(
                [this, effectCalls](const Vector3 &position, const Vector3 &motion, float strength, bool emitStones) {
                    ++*effectCalls;
                    if (particleManager) {
                        particleManager->EmitStoneDebris(position, motion, strength, emitStones);
                    }
                });
            std::filesystem::create_directories("../generated/rotation-course-review");
            std::ofstream details("../generated/rotation-course-review/" + rotationCourse + "-details.txt");
            int regionNumber = 0;
            for (const auto &r : stageMap_.GetRotationRegions()) {
                player_->SetRespawnPosition(
                    {static_cast<float>(r.control.x) - 1.2f, r.control.y - .5f, static_cast<float>(r.control.z)});
                player_->Respawn();
                InputTestPlayback::Advance(*input, 0, 0, {});
                for (int f = 0; f < 5; ++f) {
                    UpdateGamePlay();
                }
                const Int3 placed{r.x + r.size / 2, r.control.y + 2, r.z + r.size / 2 + 1};
                blockInventory_.AddBlock(BlockType::Wall, 1);
                blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
                blockPlacementController_.SetPlayerPosition(player_->GetPosition());
                const bool placedOk = blockPlacementController_.TryPlace(placed);
                details << "region=" << regionNumber++ << " player=" << player_->GetPosition().x << ","
                        << player_->GetPosition().y << "," << player_->GetPosition().z
                        << " grounded=" << player_->IsGrounded() << " placed=" << placedOk
                        << " reason=" << static_cast<int>(blockPlacementController_.LastReason());
                ok = placedOk && ok;
                InputTestPlayback::Advance(*input, 0, 0, {DIK_F});
                UpdateGamePlay();
                details << " turning=" << stageRenderer_->IsTurning();
                ok = stageRenderer_->IsTurning() && ok;
                stageRenderer_->AdvanceRegionTurn(.325f, lightCamera_->GetViewProjectionMatrix());
                details << " turning=" << stageRenderer_->IsTurning();
                ok = stageRenderer_->IsTurning() && ok;
                stageRenderer_->AdvanceRegionTurn(.325f, lightCamera_->GetViewProjectionMatrix());
                details << " finished=" << !stageRenderer_->IsTurning();
                ok = !stageRenderer_->IsTurning() && ok;
                const Int3 moved = RotationIsland::Turn(placed, false, r);
                details << " moved=" << (stageMap_.GetCell(moved)->type == BlockType::Wall);
                ok = stageMap_.GetCell(moved)->type == BlockType::Wall && ok;
                const bool undoOk = blockPlacementController_.TryUndo();
                details << " undo=" << undoOk;
                ok = undoOk && ok;
                InputTestPlayback::Advance(*input, 0, 0, {});
                UpdateGamePlay();
                InputTestPlayback::Advance(*input, 0, 0, {DIK_F, DIK_LSHIFT});
                UpdateGamePlay();
                stageRenderer_->AdvanceRegionTurn(1, lightCamera_->GetViewProjectionMatrix());
                details << " restored=" << (stageMap_.GetCell(placed)->type == BlockType::None) << "\n";
                ok = stageMap_.GetCell(placed)->type == BlockType::None && ok;
            }
            std::filesystem::create_directories("../generated/rotation-course-review");
            ok =
                *effectCalls > 0 && *effectCalls <= static_cast<int>(stageMap_.GetRotationRegions().size()) * 512 && ok;
            details << "turnParticleEvents=" << *effectCalls << "\n";
            std::ofstream("../generated/rotation-course-review/" + rotationCourse + "-verification.json")
                << "{\"success\":" << (ok ? "true" : "false")
                << ",\"regions\":" << stageMap_.GetRotationRegions().size() << ",\"actualFInputAndRotatedUndo\":true}";
            PostQuitMessage(ok ? 0 : 3);
        }
        if (CaptureEnvironment("CG2_ROTATION_VERIFY") == "1") {
            std::filesystem::create_directories("../generated/cloud-flight-review");
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            player_->SetRespawnPosition({8, 1.5f, 12});
            player_->Respawn();
            blockInventory_.AddBlock(BlockType::Wall, 1);
            blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
            blockPlacementController_.SetPlayerPosition({8, 1.5f, 12});
            const bool placedInside = blockPlacementController_.TryPlace({15, 2, 14});
            const bool turned = RotationIsland::Apply(stageMap_, player_->GetPosition(), false);
            blockPlacementController_.RotateUndo(false);
            const auto moved = RotationIsland::Turn({15, 2, 14}, false);
            const bool partMoved = stageMap_.GetCell(moved)->type == BlockType::Wall;
            const bool undo = blockPlacementController_.TryUndo() && blockInventory_.GetBlockCount() == 1 &&
                              !blockPlacementController_.TryUndo();
            const bool fixed = blockPlacementController_.TryPlace({10, 1, 12});
            RotationIsland::Apply(stageMap_, player_->GetPosition(), true);
            blockPlacementController_.RotateUndo(true);
            const bool fixedKept = stageMap_.GetCell(10, 1, 12)->type == BlockType::Wall;
            const bool fixedUndo = blockPlacementController_.TryUndo() && blockInventory_.GetBlockCount() == 1;
            blockInventory_.AddBlock(BlockType::Wall, 1, 1);
            blockPlacementController_.SetPlaceCustomId(1);
            const bool boundaryRejected = !blockPlacementController_.Evaluate({10, 3, 15}).Ready();
            bubblePickupController_.Update({15, 1.5f, 12});
            RotationIsland::Apply(stageMap_, player_->GetPosition(), false);
            blockPlacementController_.RotateUndo(false);
            const bool collectedKept = bubblePickupController_.GetCollectedCount() == 1 &&
                                       stageMap_.GetCell(15, 2, 12)->type == BlockType::None;
            RotationIsland::Apply(stageMap_, player_->GetPosition(), true);
            blockPlacementController_.RotateUndo(true);
            InputTestPlayback::Advance(*input, 0, 0, {});
            for (int frame = 0; frame < 4; ++frame) {
                UpdateGamePlay();
            }
            InputTestPlayback::Advance(*input, 0, 0, {DIK_F});
            UpdateGamePlay();
            const bool keyTurns = stageMap_.GetCell(15, 1, 8)->type != BlockType::None;
            InputTestPlayback::Advance(*input, 0, 0, {});
            UpdateGamePlay();
            InputTestPlayback::Advance(*input, 0, 0, {DIK_F, DIK_LSHIFT});
            UpdateGamePlay();
            const bool keyRestores = stageMap_.GetCell(15, 1, 8)->type == BlockType::None;
            const bool ok = placedInside && turned && partMoved && undo && fixed && fixedKept && fixedUndo &&
                            boundaryRejected && collectedKept && keyTurns && keyRestores;
            std::ofstream("../generated/cloud-flight-review/rotation-verification.json")
                << "{\"success\":" << (ok ? "true" : "false")
                << ",\"placedInside\":" << (placedInside ? "true" : "false")
                << ",\"partMoved\":" << (partMoved ? "true" : "false") << ",\"undoOnce\":" << (undo ? "true" : "false")
                << ",\"fixedKept\":" << (fixedKept && fixedUndo ? "true" : "false")
                << ",\"boundaryRejected\":" << (boundaryRejected ? "true" : "false")
                << ",\"collectedKept\":" << (collectedKept ? "true" : "false")
                << ",\"keyTurns\":" << (keyTurns ? "true" : "false")
                << ",\"keyRestores\":" << (keyRestores ? "true" : "false") << "}";
            PostQuitMessage(ok ? 0 : 3);
        }
    }
}

// 本編の撮影場面に応じて、ステージとカメラを準備する。
void GameRuntime::ConfigureCampaignCapture() {
    const auto campaignShot = CaptureEnvironment("CG2_CAMPAIGN_SHOT");
    if (!campaignShot.empty()) {
        std::filesystem::create_directories("../generated/campaign-review");
        comparisonActive_ = true;
        comparisonStarted_ = std::chrono::steady_clock::now();
        if (campaignShot == "select") {
            stageSelect_->Initialize(object3dCommon.get(), input.get(), 0);
            sceneManager_->ChangeScene(SceneType::StageSelect, *this);
        } else if (campaignShot == "clear") {
            sceneManager_->ChangeScene(SceneType::GameClear, *this);
        } else if (campaignShot == "pause") {
            sceneManager_->ChangeScene(SceneType::GamePlay, *this);
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 7);
            isGamePaused_ = true;
            pauseMenuSelection_ = 1;
        } else if (campaignShot == "rotation-editor" && rotationTrial_) {
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            sceneManager_->ChangeScene(SceneType::StageEditor, *this);
        } else if ((campaignShot == "rotation" || campaignShot == "rotation-dust") && rotationTrial_) {
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            player_->Respawn();
            const bool citadel = stageMap_.GetWidth() > 60;
            const bool dustShot = campaignShot == "rotation-dust";
            camera->SetPosition(citadel ? Vector3{45, 60, 95} : Vector3{36, 27, -14});
            camera->SetRotation(citadel ? Vector3{.699f, -3.094f, 0} : Vector3{.60f, -.66f, 0});
            camera->SetFov(citadel ? .80f : .94f);
            if (dustShot) {
                camera->SetPosition({38, 16, 27});
                camera->SetRotation({.558f, -.563f, 0});
                camera->SetFov(.70f);
            }
            camera->Update();
        } else {
            const bool rainCourse = campaignShot.starts_with("rain");
            const bool snowCourse = campaignShot.starts_with("snow");
            const bool kingdomCourse = campaignShot.starts_with("kingdom");
            const int index = kingdomCourse ? 1 : rainCourse ? 2 : snowCourse ? 3 : std::clamp(std::atoi(campaignShot.c_str()), 0, 3);
            stageSelect_->Initialize(object3dCommon.get(), input.get(), index);
            // 選択画面を実際に経由し、起動時の仮ステージを撮影しない。
            sceneManager_->ChangeScene(SceneType::StageSelect, *this);
            InputTestPlayback::Advance(*input, 0, 0, {DIK_RETURN});
            sceneManager_->Update(*this, SceneUpdateContext{lightCamera_->GetViewProjectionMatrix(), false});
            sceneFade_.Reset();
            sceneManager_->ChangeScene(SceneType::GamePlay, *this);
            startIntro_->Cancel(camera.get());
            startIntroPending_ = false;
            player_->Respawn();
            const float cx = stageMap_.GetWidth() * .5f, cz = stageMap_.GetDepth() * .5f;
            camera->SetPosition({cx + 30, 36, cz - 35});
            camera->SetRotation({.62f, -.71f, 0});
            camera->SetFov(.95f);
            camera->Update();
            if (kingdomCourse) {
                if (campaignShot == "kingdom-play") {
                    player_->SetRespawnPosition({21, 4.5f, 88});
                    player_->Respawn();
                }
                camera->SetPosition(campaignShot == "kingdom-map" ? Vector3{152, 104, 160} : Vector3{77, 50, 128});
                camera->SetRotation(campaignShot == "kingdom-map" ? Vector3{.63f, -2.394f, 0} : Vector3{.57f, -2.42f, 0});
                camera->SetFov(campaignShot == "kingdom-map" ? .95f : 1.f);
                camera->Update();
            }
            if (campaignShot == "play" || campaignShot == "inventory" || campaignShot == "rain-play" ||
                campaignShot == "snow-play" || campaignShot == "kingdom-play") {
                gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_,
                                                     stageSelect_->GetSelectedCameraPresetIndex());
                if (campaignShot == "inventory") {
                    for (int slot = 1; slot <= 5; ++slot) {
                        blockInventory_.AddBlock(BlockType::Wall, 1, slot);
                    }
                    for (const auto type : {BlockType::Wall, BlockType::Ladder, BlockType::IceBlock,
                                            BlockType::MovingFloor, BlockType::CrumblingFloor}) {
                        blockInventory_.AddBlock(type, 2);
                    }
                    blockInventoryUI_->ToggleOpen();
                }
            }
            if (campaignShot == "materials") {
                stageMap_.LoadFromFile("Resources/Stages/materialGarden.txt");
                backupMap_ = stageMap_;
                stageRenderer_->BuildFromStageMap(stageMap_);
                stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
                RefreshGoalGuideTarget();
                camera->SetPosition({14, 17, -13});
                camera->SetRotation({.59f, -.08f, 0});
                camera->SetFov(.83f);
                camera->Update();
            }
            if (campaignShot == "explorer" || campaignShot == "motions" || campaignShot == "aerial-motions") {
                // 新モデルの顔・装備・手足を実ゲームのライティングで確認する。
                if (campaignShot == "motions" || campaignShot == "aerial-motions") {
                    dioramaCapture_ = true;
                }
                const auto position = player_->GetPosition();
                player_->SetRotation({0, 0, 0});
                camera->SetPosition({position.x + 1.4f, position.y + 1.25f, position.z - 3.4f});
                camera->SetRotation({.14f, -.39f, 0});
                camera->SetFov(.52f);
                camera->Update();
            }
            if (campaignShot == "particles") {
                const Vector3 p{goalGuideTarget_.x, goalGuideTarget_.y - .5f, goalGuideTarget_.z};
                player_->SetPosition(p);
                camera->SetPosition({p.x + 5, p.y + 3, p.z - 6});
                camera->SetRotation({.30f, -.6947f, 0});
                camera->SetFov(.75f);
                camera->Update();
            }
            if (campaignShot == "pedestal") {
                // 台座とプレイヤーの大きさを、通常のゲーム用照明で比較する。
                player_->SetPosition({6.9f, 1.5f, 12});
                player_->SetRotation({0, 1.5707963f, 0});
                camera->SetPosition({10.5f, 5.f, 8.5f});
                camera->SetRotation({.609f, -.620f, 0});
                camera->SetFov(.50f);
                camera->Update();
            }
            if (campaignShot == "snow-steps") {
                player_->SetRespawnPosition({8, 4.5f, 51});
                player_->Respawn();
                gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 0);
            }
            if (campaignShot == "star") {
                for (int y = 0; y < stageMap_.GetHeight(); ++y) {
                    for (int z = 0; z < stageMap_.GetDepth(); ++z) {
                        for (int x = 0; x < stageMap_.GetWidth(); ++x) {
                            if (stageMap_.GetCell(x, y, z)->type == BlockType::Key) {
                                player_->SetPosition({static_cast<float>(x), y - .5f, static_cast<float>(z)});
                                player_->KeyUpdate(stageMap_);
                            }
                        }
                    }
                }
                stageRenderer_->BuildFromStageMap(stageMap_);
                stageMap_.ClearRebuildFlag();
                player_->SetPosition({goalGuideTarget_.x, goalGuideTarget_.y - .5f, goalGuideTarget_.z});
                isGoalReached_ = true;
                isGoalBlocked_ = false;
                const auto p = player_->GetPosition();
                camera->SetPosition({p.x + 5, p.y + 3, p.z - 6});
                camera->SetRotation({.30f, -.6947f, 0});
                camera->SetFov(.75f);
                camera->Update();
            }
        }
        sceneFade_.Reset();
    }
}
