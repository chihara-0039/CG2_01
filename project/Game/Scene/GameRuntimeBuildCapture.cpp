#include "../../Tests/InputTestPlayback.h"
// 録画ツールと探索ステージの接続。ゲームの通常ステージは変更しない。
#include "GameRuntime.h"
#include <array>
#include <utility>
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

// 足場づくりの検証用に、ステージと所持パーツを準備する。
void GameRuntime::BeginBuildTrial() {
    BeginFogTrial();
    buildTrial_ = true;
    buildAction_ = false;
    buildStatus_ = 0;
    buildStep_ = 0;
    buildReached_ = false;
    stageMap_.Initialize(14, 7, 17);
    stageMap_.SetClearColor({.48f, .64f, .76f, 1});
    stageMap_.SetLightIntensity(.8f);
    for (int x = 3; x <= 10; ++x) {
        for (int z = 2; z <= 5; ++z) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    for (int x = 3; x <= 10; ++x) {
        for (int z = 9; z <= 14; ++z) {
            stageMap_.SetBlock(x, 0, z, BlockType::Ground);
        }
    }
    stageMap_.SetBlock(5, 0, 6, BlockType::IceBlock);
    stageMap_.SetBlock(7, 1, 3, BlockType::PlayerStart);
    stageMap_.SetBlock(7, 1, 4, BlockType::BubblePickup, PackBubbleContents(BlockType::Wall, 1));
    stageMap_.SetBlock(7, 1, 12, BlockType::Goal);
    CustomBlockPart editedPart{};
    auto *part = &editedPart;
    part->id = 1;
    part->name = "Bridge";
    part->baseType = BlockType::Wall;
    part->colorR = 1;
    part->colorG = .65f;
    part->colorB = .2f;
    for (int z = 0; z < 3; ++z) {
        part->cells[0][z][1].type = BlockType::Wall;
    }
    stageMap_.SetCustomPart(1, editedPart);
    backupMap_ = stageMap_;
    stageRenderer_->BuildFromStageMap(stageMap_);
    blockInventory_.Initialize(0);
    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    player_->SetPosition({7, .5f, 3});
    // 箱庭全体を見回す視点。配置モードへ入っても注視点を維持する。
    gameplayCameraController_.SetFollowPlayerMode(false);
    gameplayCameraController_.SetCameraPivot({6.5f, 0, 8});
    gameplayCameraController_.SetAngle(-.64f);
    gameplayCameraController_.SetPitch(.60f);
    blockInventoryUI_->SetSelectedBlockType(BlockType::Wall);
    blockInventoryUI_->SetSelectedCustomId(1);
    object3dCommon->SetExplorationFog({0, 0, 0, 0}, {}, {}, {});
}

// 足場づくりの案内・検証操作・撮影時間を更新する。
void GameRuntime::UpdateBuildTrial() {
    object3dCommon->SetExplorationFog({0, 0, 0, 0}, {}, {}, {});
    if (CaptureEnvironment("CG2_BUILD_VERIFY") == "1") {
        VerifyBuilding();
        return;
    }
    if (!buildCapture_) {
        return;
    }
    const auto shot = CaptureEnvironment("CG2_BUILD_SHOT");
    const float duration = shot == "route" ? 15.0f : 10.0f;
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
    const float t = (std::max)(0.0f, elapsed - 1.5f);
    const bool playing = currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace;
    if (playing) {
        camera->SetPosition({17, 12, -5});
        camera->SetRotation({.60f, -.64f, 0});
        camera->SetFov(.8f);
        camera->Update();
        Vector3 p{7, .5f, 4};
        if (shot == "route") {
            p.z = t < 1 ? 3 + t : t < 6 ? 4 : 5 + std::clamp((t - 6) / 3.5f, 0.0f, 1.0f) * 7;
        }
        player_->SetPosition(p);
        if (shot != "route") {
            bubblePickupController_.Update(p);
        }
        blockPlacementController_.SetPlayerPosition(p);
    }
    blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
    blockPlacementController_.SetPlaceCustomId(1);
    if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
        FrameRecorder::Options o;
        o.name = CaptureEnvironment("CG2_BUILD_NAME");
        if (o.name.empty()) {
            o.name = "building";
        }
        const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
        if (!output.empty()) {
            o.directory = output;
        }
        o.gifSeconds = static_cast<int>(duration);
        if (!dxCommon->Recorder().Start(o)) {
            PostQuitMessage(2);
            return;
        }
        comparisonRecordingStarted_ = true;
    }
    if (shot == "collision") {
        const Int3 cursor{4, 0, 6};
        const auto plan = blockPlacementController_.Evaluate(cursor);
        buildStatus_ = PlacementStatus(plan.reason);
        if (t >= 3 && !buildAction_) {
            blockPlacementController_.TryPlace(cursor);
            buildAction_ = true;
        }
        // 拒否後も予定形状を残し、別の場所へ動かせることを示す。
        if (blockInventory_.HasBlock(BlockType::Wall, 1)) {
            stageRenderer_->SetPlacementPreview(stageMap_, cursor, BlockType::Wall, 1, 0, plan.Ready() ? 1 : 2);
        }
    } else if (shot == "undo") {
        const Int3 cursor{6, 0, 6};
        if (t < 3 || (t >= 5 && t < 8)) {
            const float rotation = t >= 6 ? 1.5707963f : 0;
            const auto plan = blockPlacementController_.Evaluate(cursor, rotation);
            stageRenderer_->SetPlacementPreview(stageMap_, cursor, BlockType::Wall, 1, rotation, plan.Ready() ? 1 : 2);
            buildStatus_ = t >= 5 ? 4 : 6;
        }
        if (t >= 3 && buildStep_ == 0) {
            blockPlacementController_.TryPlace(cursor);
            buildStep_ = 1;
            buildStatus_ = 3;
        }
        if (t >= 5 && buildStep_ == 1) {
            blockPlacementController_.TryUndo();
            buildStep_ = 2;
            buildStatus_ = 4;
        }
        if (t >= 8 && buildStep_ == 2) {
            blockPlacementController_.TryPlace(cursor, 1.5707963f);
            buildStep_ = 3;
            buildStatus_ = 3;
        }
    } else if (shot == "route") {
        buildStatus_ = 5;
        if (t >= 1 && buildStep_ == 0) {
            blockInventoryUI_->ToggleOpen();
            buildStep_ = 1;
        }
        if (t >= 2.5f && buildStep_ == 1) {
            blockInventoryUI_->ConfirmSelection();
            buildStep_ = 2;
        }
        if (t >= 3 && t < 5 && currentMode_ == AppMode::GamePlay_BlockPlace) {
            const Int3 cursor = t < 4 ? Int3{4, 0, 6} : Int3{6, 0, 6};
            mapCursor_->SetIndex(cursor, stageMap_);
            const auto plan = blockPlacementController_.Evaluate(cursor);
            buildStatus_ = PlacementStatus(plan.reason);
            stageRenderer_->SetPlacementPreview(stageMap_, cursor, BlockType::Wall, 1, 0, plan.Ready() ? 1 : 2);
        }
        if (t >= 5 && buildStep_ == 2) {
            if (blockPlacementController_.TryPlace({6, 0, 6})) {
                stageRenderer_->ClearPlacementPreview();
                RequestSceneChange(SceneType::GamePlay);
                buildStep_ = 3;
            }
        }
        buildReached_ = buildReached_ || isGoalReached_;
    }
    if (t >= duration && comparisonRecordingStarted_) {
        stageRenderer_->ClearPlacementPreview();
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            std::filesystem::create_directories("../generated/PR1_01/build");
            int cells = 0;
            for (int z = 6; z <= 8; ++z) {
                if (stageMap_.GetCell(5, 0, z)->variant == 1) {
                    ++cells;
                }
            }
            std::ofstream("../generated/PR1_01/build/" + CaptureEnvironment("CG2_BUILD_NAME") + ".json")
                << "{\"placedCells\":" << cells
                << ",\"inventory\":" << blockInventory_.GetBlockCount(BlockType::Wall, 1)
                << ",\"goalReached\":" << (buildReached_ ? "true" : "false") << "}";
            PostQuitMessage(shot == "route" && !buildReached_ ? 3 : 0);
        }
    }
}

// 配置と回収の検証を実行し、成功条件を記録する。
void GameRuntime::VerifyBuilding() {
    std::vector<std::pair<std::string, bool>> results;
    auto reset = [&]() {
        BeginBuildTrial();
        blockInventory_.AddBlock(BlockType::Wall, 1, 1);
        blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
        blockPlacementController_.SetPlaceCustomId(1);
        blockPlacementController_.SetPlayerPosition({7, .5f, 4});
    };
    reset();
    const bool blocked = !blockPlacementController_.TryPlace({4, 0, 6});
    results.push_back({"overlapRejectsEntireShape", blocked && stageMap_.GetCell(5, 0, 7)->type == BlockType::None &&
                                                        stageMap_.GetCell(5, 0, 8)->type == BlockType::None});
    results.push_back({"failedPlacementKeepsInventory", blockInventory_.GetBlockCount(BlockType::Wall, 1) == 1});
    results.push_back({"outsideRejected", !blockPlacementController_.TryPlace({12, 0, 15}) &&
                                              blockInventory_.GetBlockCount(BlockType::Wall, 1) == 1});
    blockPlacementController_.SetPlayerPosition({7, .5f, 7});
    results.push_back({"playerOverlapRejected", !blockPlacementController_.TryPlace({6, 1, 6})});
    blockPlacementController_.SetPlayerPosition({7, .5f, 4});
    results.push_back({"validWholeShapePlaced",
                       blockPlacementController_.TryPlace({6, 0, 6}) && stageMap_.GetCell(7, 0, 6)->variant == 1 &&
                           stageMap_.GetCell(7, 0, 7)->variant == 1 && stageMap_.GetCell(7, 0, 8)->variant == 1});
    results.push_back({"consumeOnce", blockInventory_.GetBlockCount(BlockType::Wall, 1) == 0});
    results.push_back({"noStockRejected", !blockPlacementController_.TryPlace({8, 0, 6})});
    blockPlacementController_.SetPlayerPosition({7, .5f, 7});
    results.push_back({"undoUnderPlayerRejected", !blockPlacementController_.TryUndo()});
    blockPlacementController_.SetPlayerPosition({7, .5f, 4});
    results.push_back({"undoRestoresShapeAndInventory", blockPlacementController_.TryUndo() &&
                                                            stageMap_.GetCell(7, 0, 7)->type == BlockType::None &&
                                                            blockInventory_.GetBlockCount(BlockType::Wall, 1) == 1});
    results.push_back({"secondUndoCannotDuplicate",
                       !blockPlacementController_.TryUndo() && blockInventory_.GetBlockCount(BlockType::Wall, 1) == 1});
    bool rotations = true;
    for (int i = 0; i < 4; ++i) {
        reset();
        rotations = rotations && blockPlacementController_.TryPlace({6, 0, 6}, i * 1.5707963f);
        for (int j = 0; j < 3; ++j) {
            rotations = rotations && stageMap_.GetCell(i % 2 ? 6 + j : 7, 0, i % 2 ? 7 : 6 + j)->variant == 1;
        }
    }
    results.push_back({"fourRotationsMatchCells", rotations});
    reset();
    blockPlacementController_.TryPlace({6, 0, 6});
    stageMap_.SetBlock(7, 0, 7, BlockType::IceBlock);
    results.push_back({"changedWorldUndoRejected", !blockPlacementController_.TryUndo() &&
                                                       blockInventory_.GetBlockCount(BlockType::Wall, 1) == 0 &&
                                                       stageMap_.GetCell(7, 0, 7)->type == BlockType::IceBlock});
    reset();
    stageMap_.SetCustomPart(1, CustomBlockPart{});
    results.push_back({"emptyPartRejected", !blockPlacementController_.TryPlace({6, 0, 6}) &&
                                                blockInventory_.GetBlockCount(BlockType::Wall, 1) == 1});
    reset();
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    results.push_back({"resetClearsUndo", !blockPlacementController_.HasUndo()});
    reset();
    blockInventory_.AddBlock(BlockType::MovingFloor, 1);
    blockPlacementController_.SetPlaceCustomId(0);
    blockPlacementController_.SetPlaceBlockType(BlockType::MovingFloor);
    const bool floorPlaced = blockPlacementController_.TryPlace({9, 0, 7});
    stageMap_.Update(.7f, {7, .5f, 4});
    const auto *moving = stageMap_.GetCell(9, 0, 7);
    blockPlacementController_.SetPlayerPosition(
        {9 + moving->currentOffsetX, .5f + moving->currentOffsetY, 7 + moving->currentOffsetZ});
    results.push_back({"movingUndoUnderRiderRejected", floorPlaced && !blockPlacementController_.TryUndo() &&
                                                           blockInventory_.GetBlockCount(BlockType::MovingFloor) == 0});
    blockPlacementController_.SetPlayerPosition({2, .5f, 2});
    results.push_back(
        {"movingUndoAfterAnimationRestoresOnce", blockPlacementController_.TryUndo() &&
                                                     blockInventory_.GetBlockCount(BlockType::MovingFloor) == 1 &&
                                                     !blockPlacementController_.TryUndo()});
    blockPlacementController_.TryPlace({9, 0, 7});
    stageMap_.EditCell({9, 0, 7}, [&](MapCell &cell) { cell.moveOffset.z = 8; });
    results.push_back(
        {"editedMovingFloorUndoRejected",
         !blockPlacementController_.TryUndo() && blockInventory_.GetBlockCount(BlockType::MovingFloor) == 0});
    bool passed = true;
    std::filesystem::create_directories("../generated/PR1_01/build");
    std::ofstream f("../generated/PR1_01/build/verification.json");
    f << "{";
    for (size_t i = 0; i < results.size(); ++i) {
        if (i) {
            f << ",";
        }
        f << "\"" << results[i].first << "\":" << (results[i].second ? "true" : "false");
        passed = passed && results[i].second;
    }
    f << "}";
    f.close();
    PostQuitMessage(passed ? 0 : 3);
}

// 現在の配置可否を、表示用の状態番号へ変換する。
int GameRuntime::PlacementStatus(Placement::Reason reason) const {
    static constexpr std::array<std::pair<Placement::Reason, int>, 5> statuses{{
        {Placement::Reason::Ready, 6},
        {Placement::Reason::Occupied, 2},
        {Placement::Reason::Outside, 8},
        {Placement::Reason::PlayerOverlap, 9},
        {Placement::Reason::NoInventory, 10},
    }};
    for (const auto &[key, status] : statuses) {
        if (key == reason) {
            return status;
        }
    }
    return 11;
}
