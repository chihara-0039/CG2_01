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

// 箱庭表現の検証ステージとカメラを準備する。
void GameRuntime::BeginDiorama() {
    BeginFogTrial();
    dioramaCapture_ = CaptureEnvironment("CG2_DIORAMA_CAPTURE") == "1";
    fogTrial_ = false;
    buildTrial_ = false;
    stageMap_.LoadFromFile(CaptureEnvironment("CG2_DIORAMA_SHOT") == "complexroute"
                               ? "Resources/Stages/complexRoute.txt"
                           : CaptureEnvironment("CG2_DIORAMA_SHOT") == "complex" ? "Resources/Stages/complexParts.txt"
                                                                                 : "Resources/Stages/dioramaRuins.txt");
    if (CaptureEnvironment("CG2_DIORAMA_SHOT") == "snow") {
        stageMap_.SetWeatherPresetName("Snowy");
    }
    backupMap_ = stageMap_;
    stageRenderer_->BuildFromStageMap(stageMap_);
    stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
    playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
    blockInventory_.Initialize(0);
    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    blockInventoryUI_->SetSelectedBlockType(BlockType::Wall);
    blockInventoryUI_->SetSelectedCustomId(1);
    gameplayCameraController_.ConfigureDiorama();
    RefreshGoalGuideTarget();
    object3dCommon->SetExplorationFog({0, 0, 0, 0}, {}, {}, {});
    if (CaptureEnvironment("CG2_DIORAMA_SHOT") == "complex" && dioramaCapture_) {
        complexChecksPassed_ = VerifyComplexParts();
    }
    comparisonStarted_ = std::chrono::steady_clock::now();
}

// 箱庭表現の撮影を進め、所定時間で録画を終了する。
void GameRuntime::UpdateDioramaCapture() {
    if (CaptureEnvironment("CG2_DIORAMA") != "1" || CaptureEnvironment("CG2_DIORAMA_CAPTURE") != "1") {
        return;
    }
    const auto detail = CaptureEnvironment("CG2_DIORAMA_SHOT");
    if (detail == "complexroute") {
        UpdateComplexRouteCapture();
        return;
    }
    if (detail == "complex") {
        UpdateComplexCapture();
        return;
    }
    if (detail == "overview" || detail == "rotation" || detail == "undo" || detail == "snow") {
        UpdateDioramaDetail(detail);
        return;
    }
    // Reproducible integration footage: positions are scripted, game rules are real.
    static int step = 0;
    static bool first = false, undo = false, second = false, lock = false, earlyClear = false;
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
    const float t = (std::max)(0.0f, elapsed - 1.5f);
    if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
        FrameRecorder::Options o;
        o.name = "diorama-ruins";
        o.gifSeconds = 15;
        const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
        if (!output.empty()) {
            o.directory = output;
        }
        if (!dxCommon->Recorder().Start(o)) {
            PostQuitMessage(2);
            return;
        }
        comparisonRecordingStarted_ = true;
        lock = !bubblePickupController_.AreAllPickupsCollected();
    }
    if (!isGoalReached_ && (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace)) {
        Vector3 p{4, 2.5f, 3};
        if (t >= 1 && t < 2) {
            p.z = 3 + (t - 1) * 2;
        } else if (t >= 2 && t < 5) {
            p.z = 5;
        } else if (t >= 5 && t < 7) {
            p.z = 5 + (t - 5) * 3.5f;
        } else if (t >= 7 && t < 8) {
            p = {4 + (t - 7), 2.5f, 12};
        } else if (t >= 8 && t < 9) {
            p = {5, 2.5f, 12 - (std::min)(1.0f, (t - 8) * 2)};
        } else if (t >= 9 && t < 10) {
            p = {5 + (t - 9) * 6, 2.5f, 11};
        } else if (t >= 10 && t < 10.5f) {
            p = {11, 2.5f, 11 + (t - 10) * 2};
        } else if (t >= 10.5f && t < 12) {
            p = {11, 2.5f + (t - 10.5f) * 2, 12};
        } else if (t >= 12 && t < 13) {
            p = {11 + (t - 12), 5.5f, 12};
        } else if (t >= 13) {
            p = {12 + (std::min)(1.0f, t - 13), 5.5f, 12 + (std::min)(1.0f, t - 13)};
        }
        player_->SetPosition(p);
        bubblePickupController_.Update(p);
        blockPlacementController_.SetPlayerPosition(p);
    }
    blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
    blockPlacementController_.SetPlaceCustomId(1);
    if (t >= 2 && t < 3) {
        const auto plan = blockPlacementController_.Evaluate({3, 2, 7});
        stageRenderer_->SetPlacementPreview(stageMap_, {3, 2, 7}, BlockType::Wall, 1, 0, plan.Ready() ? 1 : 2);
    }
    if (t >= 3 && step == 0) {
        first = blockPlacementController_.TryPlace({3, 2, 7});
        stageRenderer_->ClearPlacementPreview();
        ++step;
    }
    if (t >= 3.5f && step == 1) {
        undo = blockPlacementController_.TryUndo();
        ++step;
    }
    if (t >= 4 && step == 2) {
        first = blockPlacementController_.TryPlace({3, 2, 7}) && first;
        ++step;
    }
    if (t >= 8 && t < 9) {
        const auto plan = blockPlacementController_.Evaluate({7, 2, 10}, 1.5707963f);
        stageRenderer_->SetPlacementPreview(stageMap_, {7, 2, 10}, BlockType::Wall, 1, 1.5707963f,
                                            plan.Ready() ? 1 : 2);
    }
    if (t >= 9 && step == 3) {
        second = blockPlacementController_.TryPlace({7, 2, 10}, 1.5707963f);
        stageRenderer_->ClearPlacementPreview();
        ++step;
    }
    if (isGoalReached_ && (t < 13 || player_->IsOnLadder() || player_->GetPosition().y < 5.45f)) {
        earlyClear = true;
    }
    if (t >= 15 && comparisonRecordingStarted_) {
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            std::filesystem::create_directories("../generated/PR1_01/diorama");
            std::ofstream("../generated/PR1_01/diorama/verification.json")
                << "{\"goalInitiallyLocked\":" << (lock ? "true" : "false")
                << ",\"firstBridge\":" << (first ? "true" : "false") << ",\"undo\":" << (undo ? "true" : "false")
                << ",\"rotatedSecondBridge\":" << (second ? "true" : "false")
                << ",\"allPickups\":" << (bubblePickupController_.AreAllPickupsCollected() ? "true" : "false")
                << ",\"goalReached\":" << (isGoalReached_ ? "true" : "false")
                << ",\"noPrematureClear\":" << (!earlyClear ? "true" : "false") << "}";
            PostQuitMessage(first && undo && second && lock && isGoalReached_ && !earlyClear ? 0 : 3);
        }
    }
}

// 箱庭撮影で確認するパーツ・カメラ・演出を更新する。
void GameRuntime::UpdateDioramaDetail(const std::string &shot) {
    static bool setup = false, placed = false, undone = false, replaced = false;
    static int step = 0;
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
    const float t = (std::max)(0.0f, elapsed - 1.5f);
    const bool rotation = shot == "rotation", overview = shot == "overview" || shot == "snow";
    if (!setup) {
        bubblePickupController_.Update({4, 2.5f, 5});
        if (rotation || overview) {
            bubblePickupController_.Update({5, 2.5f, 12});
        }
        blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
        blockPlacementController_.SetPlaceCustomId(1);
        blockPlacementController_.SetPlayerPosition({4, 2.5f, 5});
        if (overview) {
            placed = blockPlacementController_.TryPlace({3, 2, 7});
            replaced = blockPlacementController_.TryPlace({7, 2, 10}, 1.5707963f);
        }
        setup = true;
    }
    Vector3 p = rotation ? Vector3{5, 2.5f, 11} : Vector3{4, 2.5f, 5};
    if (overview) {
        p = {4, 2.5f, 3};
    } else if (rotation && t >= 7) {
        p.x = 5 + std::clamp((t - 7) / 2, 0.0f, 1.0f) * 6;
    } else if (!rotation && t >= 8) {
        p.z = 5 + std::clamp((t - 8) / 2, 0.0f, 1.0f) * 6;
    }
    player_->SetPosition(p);
    blockPlacementController_.SetPlayerPosition(p);
    if (overview) {
        gameplayCameraController_.ConfigureDioramaShot({7.5f, 2.5f, 8}, -.85f + t * .13f, .72f, 24);
    } else if (rotation) {
        gameplayCameraController_.ConfigureDioramaShot({8, 2.5f, 11}, .7f, .8f, 14);
    } else {
        gameplayCameraController_.ConfigureDioramaShot({4, 2.0f, 8}, -.12f, .95f, 15);
    }
    if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
        FrameRecorder::Options o;
        o.name = "diorama-" + shot;
        o.gifSeconds = 10;
        const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
        if (!output.empty()) {
            o.directory = output;
        }
        if (!dxCommon->Recorder().Start(o)) {
            PostQuitMessage(2);
            return;
        }
        comparisonRecordingStarted_ = true;
    }
    if (!overview && rotation) {
        if (t < 6) {
            const Int3 origin = t < 2 ? Int3{4, 2, 10} : Int3{7, 2, 10};
            const float angle = t < 4 ? 0 : 1.5707963f;
            const auto plan = blockPlacementController_.Evaluate(origin, angle);
            stageRenderer_->SetPlacementPreview(stageMap_, origin, BlockType::Wall, 1, angle, plan.Ready() ? 1 : 2);
        }
        if (t >= 6 && step == 0) {
            placed = blockPlacementController_.TryPlace({7, 2, 10}, 1.5707963f);
            stageRenderer_->ClearPlacementPreview();
            ++step;
        }
    } else if (!overview) {
        if (t < 2 || (t >= 4 && t < 7)) {
            const float angle = t >= 5 && t < 6 ? 1.5707963f : 0;
            const auto plan = blockPlacementController_.Evaluate({3, 2, 7}, angle);
            stageRenderer_->SetPlacementPreview(stageMap_, {3, 2, 7}, BlockType::Wall, 1, angle, plan.Ready() ? 1 : 2);
        }
        if (t >= 2 && step == 0) {
            placed = blockPlacementController_.TryPlace({3, 2, 7});
            stageRenderer_->ClearPlacementPreview();
            ++step;
        }
        if (t >= 4 && step == 1) {
            undone = blockPlacementController_.TryUndo();
            ++step;
        }
        if (t >= 7 && step == 2) {
            replaced = blockPlacementController_.TryPlace({3, 2, 7});
            stageRenderer_->ClearPlacementPreview();
            ++step;
        }
    }
    if (t >= 10 && comparisonRecordingStarted_) {
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            std::filesystem::create_directories("../generated/PR1_01/diorama");
            const bool ok = placed && (rotation || (overview ? replaced : undone && replaced));
            std::ofstream("../generated/PR1_01/diorama/" + shot + ".json")
                << "{\"success\":" << (ok ? "true" : "false")
                << ",\"stock\":" << blockInventory_.GetBlockCount(BlockType::Wall, 1) << ",\"scriptedPositions\":true}";
            PostQuitMessage(ok ? 0 : 3);
        }
    }
}

// 複雑なパーツの回収・配置・保存などの検証結果を集計する。
bool GameRuntime::VerifyComplexParts() {
    std::filesystem::create_directories("../generated/PR1_01/diorama");
    std::ofstream report("../generated/PR1_01/diorama/complex-checks.json");
    report << "{\"cases\":[";
    bool all = true;
    int cases = 0, checks = 0;
    for (int slot = 2; slot <= 4; ++slot) {
        for (int turn = 0; turn < 4; ++turn) {
            StageMap map;
            map.LoadFromFile("Resources/Stages/complexParts.txt");
            BlockInventory stock;
            stock.Initialize(0);
            stock.AddBlock(BlockType::Wall, 1, slot);
            BlockPlacementController controller;
            controller.Initialize(&map, stageRenderer_.get(), &stock);
            controller.SetPlaceBlockType(BlockType::Wall);
            controller.SetPlaceCustomId(slot);
            controller.SetPlayerPosition({0, 0, 0});
            auto snapshot = [&]() {
                std::vector<std::pair<int, int>> state;
                for (int y = 0; y < map.GetHeight(); ++y) {
                    for (int z = 0; z < map.GetDepth(); ++z) {
                        for (int x = 0; x < map.GetWidth(); ++x) {
                            const auto *c = map.GetCell(x, y, z);
                            state.push_back({static_cast<int>(c->type), c->variant});
                        }
                    }
                }
                return state;
            };
            const auto baseline = snapshot();
            auto expected = baseline;
            const auto *part = map.GetCustomPart(slot);
            int count = 0;
            Int3 first{}, last{};
            // Independent fixture walk: preserve height and block kind while rotating
            // each local coordinate one quarter turn at a time.
            for (int y = 0; y < 3; ++y) {
                for (int z = 0; z < 3; ++z) {
                    for (int x = 0; x < 3; ++x) {
                        const auto type = part->cells[y][z][x].type;
                        if (type == BlockType::None) {
                            continue;
                        }
                        int rx = x, rz = z;
                        for (int k = 0; k < turn; ++k) {
                            const int next = 2 - rz;
                            rz = rx;
                            rx = next;
                        }
                        const Int3 at{6 + rx, 3 + y, 6 + rz};
                        if (count == 0) {
                            first = at;
                        }
                        last = at;
                        ++count;
                        expected[(at.y * map.GetDepth() + at.z) * map.GetWidth() + at.x] = {static_cast<int>(type),
                                                                                            slot};
                    }
                }
            }
            const float angle = turn * 1.5707963f;
            const bool exact = controller.TryPlace({6, 3, 6}, angle) && snapshot() == expected;
            const bool one = stock.GetBlockCount(BlockType::Wall, slot) == 0;
            const bool undo =
                controller.TryUndo() && snapshot() == baseline && stock.GetBlockCount(BlockType::Wall, slot) == 1;
            const bool duplicate = !controller.TryUndo() && stock.GetBlockCount(BlockType::Wall, slot) == 1;
            map.SetBlock(last, BlockType::Ground);
            const auto blockedBefore = snapshot();
            const bool blocked = !controller.TryPlace({6, 3, 6}, angle) && snapshot() == blockedBefore &&
                                 stock.GetBlockCount(BlockType::Wall, slot) == 1;
            map.RemoveBlock(last);
            const bool outside = !controller.TryPlace({17, 9, 14}, angle) && snapshot() == baseline &&
                                 stock.GetBlockCount(BlockType::Wall, slot) == 1;
            controller.SetPlayerPosition({static_cast<float>(first.x), first.y - .5f, static_cast<float>(first.z)});
            const bool body = !controller.TryPlace({6, 3, 6}, angle) && snapshot() == baseline &&
                              stock.GetBlockCount(BlockType::Wall, slot) == 1;
            const bool passed = exact && one && undo && duplicate && blocked && outside && body;
            all = all && passed;
            checks += 7;
            if (cases++) {
                report << ",";
            }
            report << "{\"part\":" << slot << ",\"turn\":" << turn << ",\"cells\":" << count
                   << ",\"exactShapeAndEmptySpaces\":" << (exact ? "true" : "false")
                   << ",\"oneStockConsumed\":" << (one ? "true" : "false")
                   << ",\"undoAllAndRefundOne\":" << (undo ? "true" : "false")
                   << ",\"noDoubleRefund\":" << (duplicate ? "true" : "false")
                   << ",\"overlapKeepsWorldAndStock\":" << (blocked ? "true" : "false")
                   << ",\"outsideKeepsWorldAndStock\":" << (outside ? "true" : "false")
                   << ",\"playerOverlapKeepsWorldAndStock\":" << (body ? "true" : "false") << "}";
        }
    }
    report << "],\"caseCount\":" << cases << ",\"checkCount\":" << checks << ",\"success\":" << (all ? "true" : "false")
           << "}";
    stageRenderer_->BuildFromStageMap(stageMap_);
    return all;
}

// 複雑なパーツを見せる自動操作と撮影を進める。
void GameRuntime::UpdateComplexCapture() {
    static bool setup = false, actionsOk = true;
    static int stage = -1, step = 0;
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
    const float t = (std::max)(0.0f, elapsed - 1.5f);
    if (!setup) {
        for (int z : {5, 7, 9}) {
            bubblePickupController_.Update({2, 2.5f, static_cast<float>(z)});
        }
        setup = true;
    }
    player_->SetPosition({2, 2.5f, 4});
    blockPlacementController_.SetPlayerPosition({2, 2.5f, 4});
    gameplayCameraController_.ConfigureDioramaShot({8, 3, 7}, -.45f + t * .02f, .7f, 23);
    if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
        FrameRecorder::Options o;
        o.name = "diorama-complex";
        o.gifSeconds = 15;
        const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
        if (!output.empty()) {
            o.directory = output;
        }
        if (!dxCommon->Recorder().Start(o)) {
            PostQuitMessage(2);
            return;
        }
        comparisonRecordingStarted_ = true;
    }
    if (t < 12) {
        const int group = static_cast<int>(t / 4), slot = group + 2;
        const float phase = t - group * 4;
        const Int3 at{3 + group * 4, 3, 6};
        if (stage != group) {
            stage = group;
            step = 0;
            blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
            blockPlacementController_.SetPlaceCustomId(slot);
        }
        if (phase < 1 || (phase >= 2 && phase < 3)) {
            const float angle = phase < .5f ? 0 : phase < 2 ? 1.5707963f : 3.1415926f;
            const auto plan = blockPlacementController_.Evaluate(at, angle);
            stageRenderer_->SetPlacementPreview(stageMap_, at, BlockType::Wall, slot, angle, plan.Ready() ? 1 : 2);
        }
        if (phase >= 1 && step == 0) {
            actionsOk = blockPlacementController_.TryPlace(at, 1.5707963f) && actionsOk;
            stageRenderer_->ClearPlacementPreview();
            step = 1;
        }
        if (phase >= 2 && step == 1) {
            actionsOk = blockPlacementController_.TryUndo() && actionsOk;
            step = 2;
        }
        if (phase >= 3 && step == 2) {
            actionsOk = blockPlacementController_.TryPlace(at, 3.1415926f) && actionsOk;
            stageRenderer_->ClearPlacementPreview();
            step = 3;
        }
    }
    if (t >= 15 && comparisonRecordingStarted_) {
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            int cells = 0;
            for (int y = 3; y < 6; ++y) {
                for (int z = 6; z < 9; ++z) {
                    for (int x = 3; x < 14; ++x) {
                        const auto *c = stageMap_.GetCell(x, y, z);
                        if (c->variant >= 2 && c->variant <= 4) {
                            ++cells;
                        }
                    }
                }
            }
            const bool ok = complexChecksPassed_ && actionsOk && cells == 40;
            std::ofstream("../generated/PR1_01/diorama/complex.json")
                << "{\"success\":" << (ok ? "true" : "false") << ",\"placedCells\":" << cells
                << ",\"scriptedPositions\":true}";
            PostQuitMessage(ok ? 0 : 3);
        }
    }
}

// Actual stage integration: pickup inventory, placement, undo, ladder and goal
// run through the normal gameplay systems; only movement/camera timing is scripted.
void GameRuntime::UpdateComplexRouteCapture() {
    static int step = 0;
    static bool ok = true, ladderSeen = false, early = false;
    const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - comparisonStarted_).count();
    const float t = (std::max)(0.0f, elapsed - 1.5f);
    if (elapsed >= 1.5f && !comparisonRecordingStarted_) {
        FrameRecorder::Options o;
        o.name = "diorama-complexroute";
        o.gifSeconds = 15;
        const auto output = CaptureEnvironment("CG2_CAPTURE_DIR");
        if (!output.empty()) {
            o.directory = output;
        }
        if (!dxCommon->Recorder().Start(o)) {
            PostQuitMessage(2);
            return;
        }
        comparisonRecordingStarted_ = true;
    }
    // Reframe smoothly before the high part enters the shot. No post-capture crop.
    const float cameraPhase = std::clamp((t - 8.5f) / 3.0f, 0.0f, 1.0f);
    const float ease = cameraPhase * cameraPhase * (3 - 2 * cameraPhase);
    gameplayCameraController_.ConfigureDioramaShot({7.5f + ease, 2.5f + 1.2f * ease, 7.5f + 1.5f * ease},
                                                   .25f - .85f * ease, .9f - .2f * ease, 21 - ease);
    if (t >= 11 && t < 13 && player_->IsOnLadder()) {
        ladderSeen = true;
    }
    if (!isGoalReached_) {
        Vector3 p{4, 2.5f, 3};
        if (t >= 1 && t < 2) {
            p.z = 3 + (t - 1) * 2;
        } else if (t >= 2 && t < 4) {
            p.z = 5;
        } else if (t >= 4 && t < 6) {
            p.z = 5 + (t - 4) * 3.5f;
        } else if (t >= 6 && t < 7) {
            p = {4 + (t - 6), 2.5f, 12};
        } else if (t >= 7 && t < 8) {
            p = {5, 2.5f, 12 - (t - 7)};
        } else if (t >= 8 && t < 9) {
            p = {5 + (t - 8) * 6, 2.5f, 11};
        } else if (t >= 9 && t < 9.5f) {
            p = {11, 2.5f, 11 - (t - 9) * 4};
        } else if (t >= 9.5f && t < 10) {
            p = {11, 2.5f, 9};
        } else if (t >= 10 && t < 10.3f) {
            p = {11 + (t - 10) / .3f, 2.5f, 9};
        } else if (t >= 10.3f && t < 11) {
            p = {12, 2.5f, 9 + (t - 10.3f) / .7f * 3};
        } else if (t >= 11 && t < 13) {
            p = {12, 2.5f + (t - 11) * 1.5f, 12};
        } else if (t >= 13) {
            p = {12 - (std::min)(1.0f, (t - 13) * 2), 5.5f, 12};
        }
        player_->SetPosition(p);
        bubblePickupController_.Update(p);
        blockPlacementController_.SetPlayerPosition(p);
    }
    blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
    const int slot = t < 7 ? 2 : t < 9.5f ? 1 : 3;
    const Int3 origin = slot == 2 ? Int3{4, 2, 7} : slot == 1 ? Int3{7, 2, 10} : Int3{10, 3, 10};
    const float angle = slot == 1 ? 1.5707963f : 0;
    blockPlacementController_.SetPlaceCustomId(slot);
    if ((t >= 2 && t < 3) || (t >= 7 && t < 8) || (t >= 9.5f && t < 10)) {
        const auto plan = blockPlacementController_.Evaluate(origin, angle);
        stageRenderer_->SetPlacementPreview(stageMap_, origin, BlockType::Wall, slot, angle, plan.Ready() ? 1 : 2);
    }
    auto place = [&]() {
        ok = blockPlacementController_.TryPlace(origin, angle) && ok;
        stageRenderer_->ClearPlacementPreview();
        ++step;
    };
    if (t >= 3 && step == 0) {
        place();
    }
    if (t >= 3.4f && step == 1) {
        ok = blockPlacementController_.TryUndo() && ok;
        ++step;
    }
    if (t >= 3.8f && step == 2) {
        place();
    }
    if (t >= 8 && step == 3) {
        place();
    }
    if (t >= 10 && step == 4) {
        place();
    }
    if (isGoalReached_ && (t < 13 || player_->IsOnLadder() || player_->GetPosition().y < 5.45f)) {
        early = true;
    }
    if (t >= 15 && comparisonRecordingStarted_) {
        if (dxCommon->Recorder().IsRecording()) {
            dxCommon->Recorder().Stop();
        }
        if (!dxCommon->Recorder().IsBusy()) {
            int l = 0, stairs = 0, ladders = 0;
            for (int y = 0; y < stageMap_.GetHeight(); ++y) {
                for (int z = 0; z < stageMap_.GetDepth(); ++z) {
                    for (int x = 0; x < stageMap_.GetWidth(); ++x) {
                        const auto *c = stageMap_.GetCell(x, y, z);
                        if (c->variant == 2 && c->type == BlockType::Wall) {
                            ++l;
                        }
                        if (c->variant == 3) {
                            if (c->type == BlockType::Wall) {
                                ++stairs;
                            }
                            if (c->type == BlockType::Ladder) {
                                ++ladders;
                            }
                        }
                    }
                }
            }
            bool support = true;
            for (int z = 7; z <= 9; ++z) {
                support = support && stageMap_.GetCell(4, 2, z)->type == BlockType::Wall;
            }
            for (int x = 7; x <= 9; ++x) {
                support = support && stageMap_.GetCell(x, 2, 11)->type == BlockType::Wall;
            }
            const bool stock = blockInventory_.GetBlockCount(BlockType::Wall, 1) == 0 &&
                               blockInventory_.GetBlockCount(BlockType::Wall, 2) == 0 &&
                               blockInventory_.GetBlockCount(BlockType::Wall, 3) == 0;
            const bool success = ok && step == 5 && l == 5 && stairs == 12 && ladders == 3 && support && stock &&
                                 ladderSeen && bubblePickupController_.AreAllPickupsCollected() && isGoalReached_ &&
                                 !early;
            std::ofstream("../generated/PR1_01/diorama/complexroute.json")
                << "{\"success\":" << (success ? "true" : "false") << ",\"scriptedPositions\":true,\"lCells\":" << l
                << ",\"stairCells\":" << stairs << ",\"ladderCells\":" << ladders
                << ",\"placementAndUndo\":" << (ok ? "true" : "false")
                << ",\"bridgeSupport\":" << (support ? "true" : "false")
                << ",\"inventoryConsumed\":" << (stock ? "true" : "false")
                << ",\"ladderDetected\":" << (ladderSeen ? "true" : "false")
                << ",\"goalReached\":" << (isGoalReached_ ? "true" : "false")
                << ",\"noPrematureClear\":" << (!early ? "true" : "false") << "}";
            PostQuitMessage(success ? 0 : 3);
        }
    }
}
