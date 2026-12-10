#include "GameRuntime.h"
#include "MathConstants.h"
#include "CaptureEnvironment.h"
#include "GameClearScene.h"
#include "Goal.h"
#include "../Stage/RotationIsland.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include "../../Tests/ExpeditionPhysicsChecks.h"
#include "../../Tests/MouseLookChecks.h"
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
#endif

// 実際のPlayer更新で、移動・梯子・取得モーションを確認する。
void GameRuntime::VerifyPlayerMotions() {
    if (CaptureEnvironment("CG2_MOTION_VERIFY") == "1") {
        std::filesystem::create_directories("../generated/explorer-motions-review");
        StageMap fixture;
        fixture.Initialize(9, 8, 9);
        for (int x = 0; x < 9; ++x) {
            for (int z = 0; z < 9; ++z) {
                fixture.SetBlock(x, 0, z, BlockType::Ground);
            }
        }
        Engine::Input script;
        player_->SetStageCollisionEnabled(true);
        player_->SetRespawnPosition({4, .5f, 3});
        player_->Respawn();
        auto *skin = player_->GetSkinnedObject();
        auto *model = skin->GetModel();
        const auto step = [&](int frames, const std::initializer_list<BYTE> &keys) {
            for (int frame = 0; frame < frames; ++frame) {
                InputTestPlayback::Advance(script, 0, 0, keys);
                player_->Update(&script, fixture, 0, Engine::Math::MakeIdentity4x4(), nullptr, true, true);
                skin->Update(nullptr, Engine::Math::MakeIdentity4x4());
            }
        };
        const auto current = [&]() {
            const int index =
                skin->IsMotionBlending() ? skin->GetBlendTargetMotionIndex() : model->GetActiveMotionIndex();
            return model->GetMotions()[index].name;
        };
        step(20, {});
        const bool idle = current() == "Idle";
        step(12, {DIK_W});
        const bool walk = current() == "Walk";
        step(12, {DIK_W, DIK_LSHIFT});
        const bool run = current() == "Run";
        step(1, {DIK_SPACE});
        step(3, {});
        const bool jump = current() == "Jump";
        bool fall = false;
        for (int frame = 0; frame < 40; ++frame) {
            step(1, {});
            fall = fall || current() == "Fall";
        }
        for (int y = 1; y <= 5; ++y) {
            fixture.SetBlock(4, y, 4, BlockType::Ladder);
        }
        player_->SetRespawnPosition({4, 1.3f, 4});
        player_->Respawn();
        step(6, {DIK_W});
        const bool ladder = current() == "Ladder";
        step(12, {});
        const float stoppedTime = skin->GetCurrentKeyframeTime();
        step(6, {});
        const bool ladderStops = std::abs(stoppedTime - skin->GetCurrentKeyframeTime()) < .0001f;
        step(3, {DIK_S});
        const bool ladderReverses = skin->GetAnimationSpeed() < 0;
        // 新しい状態が実モデルの専用クリップを選び、通常の再生経路へ渡ることを確認する。
        for (int y = 1; y < 7; ++y) {
            fixture.SetBlock(5, y, 3, BlockType::Wall);
        }
        player_->SetRespawnPosition({4.1f, 3, 3});
        player_->Respawn();
        step(1, {});
        step(1, {DIK_SPACE});
        const bool wallJump = current() == "WallJump";
        step(1, {DIK_LCONTROL});
        const bool groundPound = current() == "GroundPound";
        int jumpIndex = -1;
        bool star = false;
        for (int index = 0; index < static_cast<int>(model->GetMotions().size()); ++index) {
            if (model->GetMotions()[index].name == "Jump") {
                jumpIndex = index;
            }
            if (model->GetMotions()[index].name == "StarGet") {
                star = true;
            }
        }
        bool jumpHolds = false;
        if (jumpIndex >= 0) {
            skin->StartMotionBlend(jumpIndex, .01f);
            skin->SetCurrentKeyframeTime(0);
            skin->SetAnimationSpeed(1);
            skin->SetLoopCustomAnimation(false);
            for (int frame = 0; frame < 100; ++frame) {
                skin->Update(nullptr, Engine::Math::MakeIdentity4x4());
            }
            jumpHolds = std::abs(skin->GetCurrentKeyframeTime() - model->GetMotionDuration()) < .0001f;
        }
        const bool scale = std::abs(player_->GetVisualScale() - .8f) < .0001f;
        const bool ok = idle && walk && run && jump && fall && ladder && ladderStops && ladderReverses && star &&
                        jumpHolds && scale && wallJump && groundPound;
        std::ofstream report("../generated/explorer-motions-review/runtime-verification.json");
        report << "{\"success\":" << ok << ",\"idle\":" << idle << ",\"walk\":" << walk << ",\"run\":" << run
               << ",\"jump\":" << jump << ",\"fall\":" << fall << ",\"ladder\":" << ladder
               << ",\"ladderStops\":" << ladderStops << ",\"ladderReverses\":" << ladderReverses
               << ",\"starClip\":" << star << ",\"jumpDoesNotLoop\":" << jumpHolds
               << ",\"wallJump\":" << wallJump << ",\"groundPound\":" << groundPound
               << ",\"visualScale80Percent\":" << scale << "}";
        report.close();
        PostQuitMessage(ok ? 0 : 3);
    }
}

// 配置キーの押下、長押し、失敗時の在庫を確認する。
void GameRuntime::VerifyPlacementKeys() {
    if (CaptureEnvironment("CG2_PLACE_KEYS_VERIFY") == "1") {
        std::filesystem::create_directories("../generated/placement-keys-review");
        stageMap_.Initialize(9, 6, 9);
        for (int x = 0; x < 9; ++x) {
            for (int z = 0; z < 9; ++z) {
                stageMap_.SetBlock(x, 0, z, BlockType::Ground);
            }
        }
        stageRenderer_->BuildFromStageMap(stageMap_);
        player_->SetRespawnPosition({4, .5f, 4});
        player_->Respawn();
        blockInventory_.Initialize(0);
        blockInventory_.AddBlock(BlockType::Wall, 4);
        blockInventoryUI_->ResetForStage();
        blockInventoryUI_->SetSelectedBlockType(BlockType::Wall);
        blockInventoryUI_->SetSelectedCustomId(0);
        blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
        const auto place = [&](const Int3 &cursor, const std::initializer_list<BYTE> &keys) {
            mapCursor_->SetIndex(cursor, stageMap_);
            InputTestPlayback::Advance(*input_, 0, 0, keys);
            UpdateGamePlayBlockPlace();
        };
        place({4, 1, 5}, {});
        const bool ready = blockPlacementController_.Evaluate({4, 1, 5}, 0).Ready();
        place({4, 1, 5}, {DIK_SPACE});
        const bool space = stageMap_.GetCell(4, 1, 5)->type == BlockType::Wall && blockInventory_.GetBlockCount() == 3;
        place({5, 1, 5}, {DIK_SPACE});
        const bool hold = stageMap_.GetCell(5, 1, 5)->type == BlockType::None && blockInventory_.GetBlockCount() == 3;
        place({5, 1, 5}, {});
        place({5, 1, 5}, {DIK_SPACE});
        const bool repress =
            stageMap_.GetCell(5, 1, 5)->type == BlockType::Wall && blockInventory_.GetBlockCount() == 2;
        place({3, 1, 5}, {DIK_RETURN});
        const bool enter = stageMap_.GetCell(3, 1, 5)->type == BlockType::Wall && blockInventory_.GetBlockCount() == 1;
        place({4, 1, 4}, {});
        place({4, 1, 4}, {DIK_SPACE});
        const bool invalid =
            stageMap_.GetCell(4, 1, 4)->type == BlockType::None && blockInventory_.GetBlockCount() == 1;
        const bool noJump = std::abs(player_->GetPosition().y - .5f) < .0001f;
        const bool ok = ready && space && hold && repress && enter && invalid && noJump;
        std::ofstream report("../generated/placement-keys-review/verification.json");
        report << "{\"success\":" << ok << ",\"validPreview\":" << ready << ",\"spacePlaces\":" << space
               << ",\"heldSpaceDoesNotRepeat\":" << hold << ",\"releasedSpacePlacesAgain\":" << repress
               << ",\"enterStillPlaces\":" << enter << ",\"invalidPlacementPreservesStock\":" << invalid
               << ",\"spaceDoesNotJumpWhilePlacing\":" << noJump << "}";
        report.close();
        PostQuitMessage(ok ? 0 : 3);
    }
}

#ifdef USE_IMGUI
// 入力座標の変換と日本語のグリフを確認する。
void GameRuntime::VerifyImGuiInput() {
    if (CaptureEnvironment("CG2_IMGUI_VERIFY") == "1") {
        auto &io = ImGui::GetIO();
        io.Fonts->Build();
        bool glyphs = true;
        const char *labels = "掴む　遺跡　砂埃　鍵　配置　選択　←→↑↓　×";
        for (const unsigned char *c = reinterpret_cast<const unsigned char *>(labels); *c;) {
            unsigned int code = *c++;
            if (code >= 0xE0) {
                code = ((code & 0x0F) << 12) | ((c[0] & 0x3F) << 6) | (c[1] & 0x3F);
                c += 2;
            } else if (code >= 0xC0) {
                code = ((code & 0x1F) << 6) | (*c++ & 0x3F);
            }
            glyphs = glyphs && io.FontDefault->FindGlyphNoFallback(static_cast<ImWchar>(code)) != nullptr;
        }
        bool coordinates = true;
        RECT client{};
        GetClientRect(winApp_->GetHwnd(), &client);
        for (const ImVec2 logical : {ImVec2(1280, 720), ImVec2(1920, 1080), ImVec2(2560, 1440)}) {
            ImGui_ImplWin32_SetLogicalDisplaySize(logical);
            for (int point = 1; point <= 3; ++point) {
                const int x = client.right * point / 4;
                const int y = client.bottom * point / 4;
                ImGui_ImplWin32_WndProcHandler(winApp_->GetHwnd(), WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
                ImGui_ImplWin32_NewFrame();
                ImGui::NewFrame();
                coordinates = coordinates && std::abs(io.MousePos.x - x * logical.x / client.right) < 1.0f &&
                              std::abs(io.MousePos.y - y * logical.y / client.bottom) < 1.0f;
                ImGui::EndFrame();
            }
        }
        ImGui_ImplWin32_SetLogicalDisplaySize(ImVec2(Engine::WinApp::kWindowWidth, Engine::WinApp::kWindowHeight));
        std::filesystem::create_directories("../generated/editor-ui-review");
        std::ofstream("../generated/editor-ui-review/imgui-verification.json")
            << "{\"success\":" << (glyphs && coordinates) << ",\"glyphs\":" << glyphs
            << ",\"coordinates\":" << coordinates << "}";
        PostQuitMessage(glyphs && coordinates ? 0 : 3);
    }
}
#endif

// 一時マップでエディタの配置・削除キーを確認する。
void GameRuntime::VerifyEditorKeys() {
    if (CaptureEnvironment("CG2_EDITOR_UI_VERIFY") == "1") {
        std::filesystem::create_directories("../generated/editor-ui-review");
        stageMap_.Initialize(9, 6, 9);
        stageRenderer_->BuildFromStageMap(stageMap_);
        mapCursor_->SetIndex({4, 1, 4}, stageMap_);
        StageEditorController editor;
        editor.Initialize();
        editor.SetSelectedBlockType(BlockType::Wall);
        const auto update = [&](const std::initializer_list<BYTE> &keys) {
            InputTestPlayback::Advance(*input_, 0, 0, keys);
            editor.Update(input_.get(), stageMap_, stageRenderer_.get(), mapCursor_.get(), lightCamera_.get(),
                          player_.get(), camera_.get());
        };
        update({DIK_SPACE});
        const bool space = stageMap_.GetCell(4, 1, 4)->type == BlockType::Wall;
        update({DIK_DELETE});
        const bool remove = stageMap_.GetCell(4, 1, 4)->type == BlockType::None;
        update({DIK_RETURN});
        const bool enter = stageMap_.GetCell(4, 1, 4)->type == BlockType::Wall;
        const bool ok = space && remove && enter;
        std::ofstream report("../generated/editor-ui-review/verification.json");
        report << "{\"success\":" << ok << ",\"spacePlaces\":" << space << ",\"deleteErases\":" << remove
               << ",\"enterPlaces\":" << enter << "}";
        report.close();
        PostQuitMessage(ok ? 0 : 3);
    }
}

// シャボン玉の回収条件と在庫反映を確認する。
void GameRuntime::VerifyBubblePickups() {
    if (CaptureEnvironment("CG2_PICKUP_VERIFY") == "1") {
        StageMap fixture;
        fixture.Initialize(8, 6, 8);
        fixture.SetBlock(3, 0, 3, BlockType::BubblePickup, PackBubbleContents(BlockType::Wall, 0));
        fixture.SetBlock(3, 1, 3, BlockType::Ground);
        BlockInventory stock;
        stock.Initialize(0);
        BubblePickupController pickups;
        pickups.Initialize(&fixture, stageRenderer_.get(), &stock);
        pickups.Update({3, 1.5f, 3});
        const bool floorProtected =
            fixture.GetCell(3, 0, 3)->type == BlockType::BubblePickup && stock.GetBlockCount() == 0;
        fixture.SetBlock(3, 2, 3, BlockType::BubblePickup, PackBubbleContents(BlockType::Wall, 0));
        pickups.Update({3, 1.5f, 3});
        const bool collected = fixture.GetCell(3, 2, 3)->type == BlockType::None && stock.GetBlockCount() == 1;
        fixture.SetBlock(4, 2, 3, BlockType::BubblePickup, PackBubbleContents(BlockType::Star, 0));
        pickups.Update({4, 1.5f, 3});
        const bool invalidProtected = fixture.GetCell(4, 2, 3)->type == BlockType::BubblePickup &&
                                      stock.GetBlockCount() == 1 && pickups.GetCollectedCount() == 1;
        const bool ok = floorProtected && collected && invalidProtected;
        std::ofstream("../generated/expedition-review/pickup-verification.json")
            << "{\"success\":" << (ok ? "true" : "false")
            << ",\"floorProtected\":" << (floorProtected ? "true" : "false")
            << ",\"reachableCollected\":" << (collected ? "true" : "false")
            << ",\"invalidContentsPreserved\":" << (invalidProtected ? "true" : "false") << "}";
        PostQuitMessage(ok ? 0 : 3);
    }
}

// ステージ再開時に入力と配置状態が持ち越されないことを確認する。
void GameRuntime::VerifyStageSession() {
    if (CaptureEnvironment("CG2_SESSION_VERIFY") == "1") {
        stageSelect_->Initialize(object3dCommon_.get(), input_.get(), 3);
        blockInventory_.AddBlock(BlockType::Wall, 1, 1);
        blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
        blockPlacementController_.SetPlaceCustomId(1);
        blockPlacementController_.SetPlayerPosition({6, 1.5f, 6});
        const bool placed = blockPlacementController_.TryPlace({37, 0, 5});
        blockInventory_.AddBlock(BlockType::Wall, 2, 1);
        const bool pending = blockInventoryUI_->SelectShortcut(1);
        blockInventoryUI_->ToggleOpen();
        placeRotationY_ = 1.57f;
        useFirstPersonCamera_ = true;
        isGamePaused_ = true;
        ReturnToStageSelect();
        const bool stockReset = blockInventory_.GetBlockCount() == 0;
        const bool undoReset = !blockPlacementController_.HasUndo();
        const bool uiReset = !blockInventoryUI_->IsActive() && !blockInventoryUI_->ConsumeUseRequest() &&
                             blockInventoryUI_->GetSelectedBlockType() == BlockType::None;
        const bool modesReset = placeRotationY_ == 0 && !useFirstPersonCamera_ && !isGamePaused_;
        const bool mapRestored = stageMap_.GetCell(37, 0, 5)->type == BlockType::None;
        const bool selectionKept = stageSelect_->GetSelectedIndex() == 3;
        InputTestPlayback::Advance(*input_, 0, 0, {DIK_SPACE});
        stageSelect_->Update();
        const bool confirmed = stageSelect_->IsFnished();
        stageSelect_->ReportLoadFailure();
        const bool failureStaysSelectable =
            confirmed && !stageSelect_->IsFnished() && stageSelect_->GetSelectedIndex() == 3;
        const bool ok = placed && pending && stockReset && undoReset && uiReset && modesReset && mapRestored &&
                        selectionKept && failureStaysSelectable;
        std::ofstream("../generated/expedition-review/session-verification.json")
            << "{\"success\":" << (ok ? "true" : "false") << ",\"inventoryReset\":" << (stockReset ? "true" : "false")
            << ",\"undoReset\":" << (undoReset ? "true" : "false")
            << ",\"pendingUiRequestCleared\":" << (uiReset ? "true" : "false")
            << ",\"modesReset\":" << (modesReset ? "true" : "false")
            << ",\"mapRestored\":" << (mapRestored ? "true" : "false")
            << ",\"selectionPreserved\":" << (selectionKept ? "true" : "false")
            << ",\"failedSelectionCanRetry\":" << (failureStaysSelectable ? "true" : "false") << "}";
        PostQuitMessage(ok ? 0 : 3);
    }
}

// 配置中のカーソルとカメラ入力の独立性を確認する。
void GameRuntime::VerifyPlacementCamera() {
    if (CaptureEnvironment("CG2_PLACEMENT_VERIFY") == "1") {
        POINT savedCursor{};
        GetCursorPos(&savedCursor);
        SetForegroundWindow(winApp_->GetHwnd());
        Engine::Input script;
        script.Initialize(winApp_.get());
        const auto region = script.CameraMouseRegion();
        POINT center{(region.left + region.right) / 2, (region.top + region.bottom) / 2};
        ClientToScreen(winApp_->GetHwnd(), &center);
        SetCursorPos(center.x, center.y);
        Engine::Camera testCamera;
        GameplayCameraController controller;
        controller.Initialize();
        controller.ResetCamera(&testCamera, player_.get(), stageMap_, 7);
        // 視点操作へ入った最初の差分は破棄されるため、ゼロ入力で開始を済ませる。
        InputTestPlayback::Advance(script, 0, 0);
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), true);
        const float fov = controller.GetFov();
        const auto initial = testCamera.GetPosition();
        StageEditorController editor;
        editor.Initialize();
        mapCursor_->SetIndex({17, 1, 9}, stageMap_);
        InputTestPlayback::Advance(script, 0, 0, {DIK_Q});
        editor.HandleCursorInput(&script, stageMap_, mapCursor_.get(), lightCamera_.get(), &testCamera);
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), true);
        const auto afterQ = testCamera.GetPosition();
        const bool qOnlyCursor = mapCursor_->GetIndex().y == 2 && controller.GetFov() == fov && initial.x == afterQ.x &&
                                 initial.y == afterQ.y && initial.z == afterQ.z;
        InputTestPlayback::Advance(script, 0, 0, {DIK_E});
        editor.HandleCursorInput(&script, stageMap_, mapCursor_.get(), lightCamera_.get(), &testCamera);
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), true);
        const bool eOnlyCursor = mapCursor_->GetIndex().y == 1 && controller.GetFov() == fov;
        InputTestPlayback::Advance(script, 0, 0, {});
        InputTestPlayback::Mouse(script, 30, -20);
        const float angle = controller.GetAngle();
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), true);
        const bool mouseOrbit = controller.GetAngle() != angle && controller.GetFov() == fov;
        InputTestPlayback::Mouse(script, 0, 0, 0);
        const float afterOrbit = controller.GetAngle();
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), true);
        const bool leftNoOrbit = controller.GetAngle() == afterOrbit;
        InputTestPlayback::Mouse(script, 0, 0);
        InputTestPlayback::Advance(script, 0, 0, {DIK_Q});
        controller.Update(&script, &testCamera, winApp_.get(), player_.get(), false);
        const bool playZoom = controller.GetFov() > fov;
        controller.TogglePlayerFollow(player_.get());
        const bool followDisabled = !controller.IsFollowPlayerMode();
        controller.TogglePlayerFollow(player_.get());
        const bool followRestored = controller.IsFollowPlayerMode();
        const bool ok =
            qOnlyCursor && eOnlyCursor && mouseOrbit && leftNoOrbit && playZoom && followDisabled && followRestored;
        SetCursorPos(savedCursor.x, savedCursor.y);
        std::ofstream("../generated/expedition-review/placement-controls.json")
            << "{\"success\":" << (ok ? "true" : "false") << ",\"qOnlyCursor\":" << (qOnlyCursor ? "true" : "false")
            << ",\"eOnlyCursor\":" << (eOnlyCursor ? "true" : "false")
            << ",\"mouseMovementOrbits\":" << (mouseOrbit ? "true" : "false")
            << ",\"leftClickDoesNotOrbit\":" << (leftNoOrbit ? "true" : "false")
            << ",\"normalPlayKeyboardZoom\":" << (playZoom ? "true" : "false")
            << ",\"followCanDisable\":" << (followDisabled ? "true" : "false")
            << ",\"followCanRestore\":" << (followRestored ? "true" : "false") << "}";
        PostQuitMessage(ok ? 0 : 3);
    }
}

// 探索ステージのゴール条件と再開処理を確認する。
void GameRuntime::VerifyExpeditionFlow() {
    if (CaptureEnvironment("CG2_EXPEDITION_VERIFY") == "1") {
        int placedFeedback = 0, undoFeedback = 0, collectedFeedback = 0;
        blockPlacementController_.SetFeedbackCallback([&](const Engine::Vector3 &, bool undo) {
            if (undo) {
                ++undoFeedback;
            } else {
                ++placedFeedback;
            }
        });
        bubblePickupController_.SetCollectCallback([&](const Engine::Vector3 &) { ++collectedFeedback; });
        bool collected = true, selected = true, placed = true, undo = true, roundtrip = true;
        stageMap_.SaveToFile("../generated/expedition-review/roundtrip.txt");
        StageMap restored;
        restored.LoadFromFile("../generated/expedition-review/roundtrip.txt");
        roundtrip = restored.GetWidth() == 40 && restored.GetHeight() == 12 &&
                    restored.GetVisualStyle() == "Miniature" && restored.GetCell(5, 4, 33)->doorTargetIndex.x == 6 &&
                    restored.GetCell(25, 3, 17)->moveOffset.z == 6;
        for (int slot = 1; slot <= 5; ++slot) {
            roundtrip = roundtrip && restored.GetCustomPart(slot)->name == stageMap_.GetCustomPart(slot)->name;
            for (int y = 0; y < 3; ++y) {
                for (int z = 0; z < 3; ++z) {
                    for (int x = 0; x < 3; ++x) {
                        roundtrip = roundtrip && restored.GetCustomPart(slot)->cells[y][z][x].type ==
                                                     stageMap_.GetCustomPart(slot)->cells[y][z][x].type;
                    }
                }
            }
        }
        for (int y = 0; y < stageMap_.GetHeight(); ++y) {
            for (int z = 0; z < stageMap_.GetDepth(); ++z) {
                for (int x = 0; x < stageMap_.GetWidth(); ++x) {
                    if (stageMap_.GetCell(x, y, z)->type == BlockType::BubblePickup) {
                        bubblePickupController_.Update({static_cast<float>(x), y - 0.5f, static_cast<float>(z)});
                    }
                }
            }
        }
        collected =
            bubblePickupController_.AreAllPickupsCollected() && bubblePickupController_.GetTotalPickupCount() == 10;
        for (int slot = 1; slot <= 5; ++slot) {
            selected = blockInventoryUI_->SelectShortcut(slot) && blockInventoryUI_->GetSelectedCustomId() == slot &&
                       blockInventoryUI_->ConsumeUseRequest() && selected;
            blockPlacementController_.SetPlaceBlockType(BlockType::Wall);
            blockPlacementController_.SetPlaceCustomId(slot);
            blockPlacementController_.SetPlayerPosition({6, 1.5f, 6});
            placed = blockPlacementController_.TryPlace({37, 0, slot * 5}, Engine::Math::kHalfPi) &&
                     blockInventory_.GetBlockCount(BlockType::Wall, slot) == 0 && placed;
            undo = blockPlacementController_.TryUndo() && blockInventory_.GetBlockCount(BlockType::Wall, slot) == 1 &&
                   !blockPlacementController_.TryUndo() && undo;
        }
        bool normalSlots = true, zeroStockRejected = true;
        const BlockType kinds[] = {BlockType::CrumblingFloor, BlockType::Wall, BlockType::Ladder, BlockType::IceBlock,
                                   BlockType::MovingFloor};
        const int digits[] = {0, 6, 7, 8, 9};
        for (int i = 0; i < 5; ++i) {
            normalSlots = blockInventoryUI_->SelectShortcut(digits[i]) &&
                          blockInventoryUI_->GetSelectedBlockType() == kinds[i] &&
                          blockInventoryUI_->ConsumeUseRequest() && normalSlots;
            blockInventory_.ConsumeBlock(kinds[i], 1);
            zeroStockRejected = !blockInventoryUI_->SelectShortcut(digits[i]) && zeroStockRejected;
            blockInventory_.AddBlock(kinds[i], 1);
        }
        const bool emptyRejected = !blockInventoryUI_->SelectShortcut(42);
        const bool invalidPlace = !blockPlacementController_.TryPlace({-1, -1, -1});
        const bool feedbackOk = invalidPlace && placedFeedback == 5 && undoFeedback == 5 && collectedFeedback == 10;
        blockPlacementController_.SetFeedbackCallback({});
        bubblePickupController_.SetCollectCallback({});
        std::ofstream("../generated/expedition-review/particle-events.json")
            << "{\"success\":" << (feedbackOk ? "true" : "false") << ",\"placed\":" << placedFeedback
            << ",\"undone\":" << undoFeedback << ",\"collected\":" << collectedFeedback << "}";
        const bool ok = feedbackOk && collected && selected && placed && undo && roundtrip && emptyRejected &&
                        normalSlots && zeroStockRejected;
        std::ofstream("../generated/expedition-review/native-verification.json")
            << "{\"success\":" << (ok ? "true" : "false") << ",\"saveLoad\":" << (roundtrip ? "true" : "false")
            << ",\"collectTenBubbles\":" << (collected ? "true" : "false")
            << ",\"quickSelectFiveParts\":" << (selected ? "true" : "false")
            << ",\"rotateAndPlaceFiveParts\":" << (placed ? "true" : "false")
            << ",\"undoRestoresStockOnce\":" << (undo ? "true" : "false")
            << ",\"normalQuickSlots\":" << (normalSlots ? "true" : "false")
            << ",\"zeroStockRejected\":" << (zeroStockRejected ? "true" : "false") << "}";
        PostQuitMessage(ok ? 0 : 3);
    }
}

// ポーズとリザルトのキーボード選択を確認する。
void GameRuntime::VerifyMenuNavigation() {
    if (CaptureEnvironment("CG2_MENU_VERIFY") == "1") {
        std::filesystem::create_directories("../generated/menu-review");
        bool ok = true;
        // 実際の入力更新を通し、開いたキーの押しっぱなしで即決定しないことも確認する。
        const auto resetPlay = [&]() {
            sceneFade_.Reset();
            sceneManager_->ChangeScene(SceneType::GamePlay, *this);
            startIntro_->Cancel(camera_.get());
            startIntroPending_ = false;
            isGamePaused_ = false;
            blockInventoryUI_->ResetForStage();
        };
        const auto key = [&](BYTE code) {
            InputTestPlayback::Advance(*input_, 0, 0, {});
            InputTestPlayback::Advance(*input_, 0, 0, {code});
            UpdateSceneTransition();
        };
        resetPlay();
        key(DIK_ESCAPE);
        ok = ok && isGamePaused_ && pauseMenuSelection_ == 0;
        key(DIK_UP);
        ok = ok && pauseMenuSelection_ == 2;
        key(DIK_DOWN);
        key(DIK_RETURN);
        ok = ok && !isGamePaused_ && sceneFade_.CurrentPhase() == SceneFadePhase::None;
        key(DIK_ESCAPE);
        key(DIK_S);
        key(DIK_SPACE);
        const bool stageSelect = !isGamePaused_ && pendingSceneType_ == SceneType::StageSelect;
        resetPlay();
        key(DIK_ESCAPE);
        key(DIK_A);
        key(DIK_RETURN);
        const bool title = !isGamePaused_ && pendingSceneType_ == SceneType::Title;
        resetPlay();
        key(DIK_ESCAPE);
        key(DIK_ESCAPE);
        ok = ok && !isGamePaused_;
        sceneFade_.Reset();
        sceneManager_->ChangeScene(SceneType::GameClear, *this);
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
        GameClearScene::HandleNavigation(*this, false);
        const bool blocked = sceneFade_.CurrentPhase() == SceneFadePhase::None;
        GameClearScene::HandleNavigation(*this, true);
        const bool resultSelect = pendingSceneType_ == SceneType::StageSelect;
        sceneFade_.Reset();
        sceneManager_->ChangeScene(SceneType::GameClear, *this);
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Advance(*input_, 0, 0, {DIK_D});
        GameClearScene::HandleNavigation(*this, true);
        const bool resultMoved = GetResultMenuSelection() == 1;
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Advance(*input_, 0, 0, {DIK_SPACE});
        GameClearScene::HandleNavigation(*this, true);
        const bool resultTitle = pendingSceneType_ == SceneType::Title;
        ok = ok && stageSelect && title && blocked && resultSelect && resultMoved && resultTitle;
        std::ofstream report("../generated/menu-review/verification.json");
        report << "{\"success\":" << (ok ? "true" : "false") << ",\"pauseStageSelect\":" << stageSelect
               << ",\"pauseTitle\":" << title << ",\"resultInputBlockedUntilReady\":" << blocked
               << ",\"resultStageSelect\":" << resultSelect << ",\"resultSelectionMoved\":" << resultMoved
               << ",\"resultTitle\":" << resultTitle << "}";
        report.close();
        PostQuitMessage(ok ? 0 : 3);
    }
}

// 本編各ステージの鍵・ゴール・シーン復帰を確認する。
void GameRuntime::VerifyCampaignFlow() {
    if (CaptureEnvironment("CG2_CAMPAIGN_VERIFY") == "1") {
        std::filesystem::create_directories("../generated/campaign-review");
        bool all = true;
        std::ofstream report("../generated/campaign-review/verification.json");
        report << "{\"courses\":[";
        stageSelect_->Initialize(object3dCommon_.get(), input_.get(), 0);
        bool navigation = stageSelect_->GetStageCount() == 4;
        const float initialAngle = stageSelect_->GetPreviewAngle();
        for (int index = 1; index <= 4; ++index) {
            InputTestPlayback::Advance(*input_, 0, 0, {});
            stageSelect_->Update();
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_DOWN});
            stageSelect_->Update();
            navigation = navigation && stageSelect_->GetSelectedIndex() == index % 4;
        }
        const bool rotating = stageSelect_->GetPreviewAngle() != initialAngle;
        navigation = navigation && rotating;
        const float beforeDrag = stageSelect_->GetPreviewAngle();
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Mouse(*input_, 24, 8, 1);
        stageSelect_->Update();
        const bool manualOrbit = stageSelect_->GetPreviewAngle() - beforeDrag > .1f;
        InputTestPlayback::Mouse(*input_, 0, 0);
        navigation = navigation && manualOrbit;
        for (int index = 0; index < 4; ++index) {
            sceneFade_.Reset();
            sceneManager_->ChangeScene(SceneType::StageSelect, *this);
            stageSelect_->Initialize(object3dCommon_.get(), input_.get(), index);
            InputTestPlayback::Advance(*input_, 0, 0, {});
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
            sceneManager_->Update(*this, SceneUpdateContext{lightCamera_->GetViewProjectionMatrix(), false});
            const bool selected =
                pendingSceneType_ == SceneType::GamePlay && sceneFade_.CurrentPhase() == SceneFadePhase::FadingOut;
            sceneFade_.Reset();
            sceneManager_->ChangeScene(SceneType::GamePlay, *this);
            startIntro_->Cancel(camera_.get());
            startIntroPending_ = false;
            player_->Respawn();
            isGamePaused_ = false;
            dioramaCapture_ = false;
            comparisonActive_ = false;
            InputTestPlayback::Advance(*input_, 0, 0, {});
            Engine::Vector3 goal{};
            std::vector<Engine::Vector3> bubbles, keys;
            for (int y = 0; y < stageMap_.GetHeight(); ++y) {
                for (int z = 0; z < stageMap_.GetDepth(); ++z) {
                    for (int x = 0; x < stageMap_.GetWidth(); ++x) {
                        const auto *cell = stageMap_.GetCell(x, y, z);
                        if (cell->type == BlockType::Goal) {
                            goal = {static_cast<float>(x), y - .5f, static_cast<float>(z)};
                        }
                        if (cell->type == BlockType::BubblePickup) {
                            bubbles.push_back({static_cast<float>(x), y - .5f, static_cast<float>(z)});
                        }
                        if (cell->type == BlockType::Key) {
                            keys.push_back({static_cast<float>(x), y - .5f, static_cast<float>(z)});
                        }
                    }
                }
            }
            player_->SetPosition(goal);
            UpdateGamePlay();
            const bool locked = isGoalBlocked_ && !isGoalReached_;
            const bool normalOcclusion = ShouldShowPlayerOcclusion();
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_F1});
            UpdateGameplayUserInterface();
            const bool helpOpened = showControlHelp_;
            InputTestPlayback::Advance(*input_, 0, 0, {});
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_F1});
            UpdateGameplayUserInterface();
            const bool helpToggled = helpOpened && !showControlHelp_;
            InputTestPlayback::Advance(*input_, 0, 0, {});
            for (const auto &position : bubbles) {
                bubblePickupController_.Update(position);
            }
            player_->SetPosition(goal);
            UpdateGamePlay();
            const bool bubblesDoNotUnlock = !isGoalReached_ && isGoalBlocked_;
            for (const auto &p : keys) {
                player_->SetPosition(p);
                InputTestPlayback::Advance(*input_, 0, 0, {});
                InputTestPlayback::Advance(*input_, 0, 0, {DIK_F});
                player_->KeyUpdate(stageMap_);
            }
            InputTestPlayback::Advance(*input_, 0, 0, {});
            const bool collected = player_->GetCollectedLevelKeys() == objectiveKeyTotal_ &&
                                   objectiveKeyTotal_ == static_cast<int>(keys.size());
            player_->SetPosition(goal);
            UpdateGamePlay();
            const bool goalReached = isGoalReached_;
            stageMap_ = backupMap_;
            stageRenderer_->BuildFromStageMap(stageMap_);
            RefreshGoalGuideTarget();
            player_->Respawn();
            blockInventory_.Initialize(0);
            bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
            isGoalReached_ = false;
            for (const auto &p : keys) {
                player_->SetPosition(p);
                InputTestPlayback::Advance(*input_, 0, 0, {});
                InputTestPlayback::Advance(*input_, 0, 0, {DIK_F});
                player_->KeyUpdate(stageMap_);
            }
            InputTestPlayback::Advance(*input_, 0, 0, {});
            player_->SetPosition(goal);
            UpdateGamePlay();
            const bool keysAloneUnlock = isGoalReached_ && bubblePickupController_.GetCollectedCount() == 0;
            const bool goalHighlightSuppressed = !ShouldShowPlayerOcclusion();
            UpdatePlayerCameraAndTransform(camera_->GetViewMatrix(), camera_->GetProjectionMatrix(),
                                           lightCamera_->GetViewProjectionMatrix());
            bool finalCameraMatches = true;
            if (player_->GetSkinnedObject() && player_->GetSkinnedObject()->GetObject3d()) {
                const auto &uploaded = player_->GetSkinnedObject()->GetObject3d()->GetUploadedTransform();
                const auto expected = Engine::Math::Multiply(
                    uploaded.world, Engine::Math::Multiply(camera_->GetViewMatrix(), camera_->GetProjectionMatrix()));
                for (int row = 0; row < 4; ++row) {
                    for (int col = 0; col < 4; ++col) {
                        finalCameraMatches =
                            finalCameraMatches && std::abs(uploaded.wvp.m[row][col] - expected.m[row][col]) < .0001f;
                    }
                }
            }
            sceneFade_.Reset();
            goalCelebrationTimer_ = StarGet::kDuration;
            sceneManager_->Update(*this, SceneUpdateContext{lightCamera_->GetViewProjectionMatrix(), false});
            const bool clearRequested =
                sceneFade_.CurrentPhase() == SceneFadePhase::FadingOut && pendingSceneType_ == SceneType::GameClear;
            sceneFade_.Reset();
            sceneManager_->ChangeScene(SceneType::GameClear, *this);
            InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
            GameClearScene::HandleNavigation(*this, true);
            const bool returned = sceneFade_.CurrentPhase() == SceneFadePhase::FadingOut &&
                                  pendingSceneType_ == SceneType::StageSelect &&
                                  stageSelect_->GetSelectedIndex() == index && blockInventory_.GetBlockCount() == 0;
            const bool ok = selected && locked && normalOcclusion && helpToggled && bubblesDoNotUnlock &&
                            keysAloneUnlock && finalCameraMatches && collected && goalReached &&
                            goalHighlightSuppressed && clearRequested && returned;
            all = all && ok;
            if (index > 0) {
                report << ",";
            }
            report << "{\"index\":" << index << ",\"selected\":" << (selected ? "true" : "false")
                   << ",\"lockedBeforeCollection\":" << (locked ? "true" : "false")
                   << ",\"keysAloneUnlock\":" << (keysAloneUnlock ? "true" : "false")
                   << ",\"bubblesDoNotUnlock\":" << (bubblesDoNotUnlock ? "true" : "false")
                   << ",\"finalCameraMatches\":" << (finalCameraMatches ? "true" : "false")
                   << ",\"allKeysCollected\":" << (collected ? "true" : "false")
                   << ",\"goalReached\":" << (goalReached ? "true" : "false")
                   << ",\"normalOcclusionEnabled\":" << (normalOcclusion ? "true" : "false")
                   << ",\"helpToggle\":" << (helpToggled ? "true" : "false")
                   << ",\"goalHighlightSuppressed\":" << (goalHighlightSuppressed ? "true" : "false")
                   << ",\"clearRequested\":" << (clearRequested ? "true" : "false")
                   << ",\"returnedToSelection\":" << (returned ? "true" : "false") << "}";
        }
        sceneFade_.Reset();
        sceneManager_->ChangeScene(SceneType::GameClear, *this);
        InputTestPlayback::Advance(*input_, 0, 0, {});
        InputTestPlayback::Advance(*input_, 0, 0, {DIK_ESCAPE});
        GameClearScene::HandleNavigation(*this, true);
        const bool titleReturn =
            pendingSceneType_ == SceneType::Title && sceneFade_.CurrentPhase() == SceneFadePhase::FadingOut;
        report << "],\"allFourSelectable\":" << (navigation ? "true" : "false")
               << ",\"clearEscapeReturnsTitle\":" << (titleReturn ? "true" : "false")
               << ",\"success\":" << (all && navigation && titleReturn ? "true" : "false") << "}";
        report.close();
        PostQuitMessage(all && navigation && titleReturn ? 0 : 3);
    }
}

// 本編の選択と実F入力を通して、大回転・物理停止・カメラ復帰・逆回転を検証する。
void GameRuntime::VerifyKingdomRotation() {
    if (CaptureEnvironment("CG2_KINGDOM_VERIFY") != "1") {
        return;
    }
    std::filesystem::create_directories("../generated/kingdom-review");
    sceneFade_.Reset();
    sceneManager_->ChangeScene(SceneType::StageSelect, *this);
    stageSelect_->Initialize(object3dCommon_.get(), input_.get(), 1);
    InputTestPlayback::Advance(*input_, 0, 0, {});
    InputTestPlayback::Advance(*input_, 0, 0, {DIK_RETURN});
    sceneManager_->Update(*this, SceneUpdateContext{lightCamera_->GetViewProjectionMatrix(), false});
    sceneFade_.Reset();
    sceneManager_->ChangeScene(SceneType::GamePlay, *this);
    startIntro_->Cancel(camera_.get());
    startIntroPending_ = false;
    isGamePaused_ = false;
    bool selected = stageSelect_->GetSelectedFileName() == "rotationKingdom.txt" &&
                    stageMap_.GetRotationRegions().size() == 3;
    if (!selected) {
        std::ofstream("../generated/kingdom-review/native-input.json") << "{\"success\":false,\"selected\":false}";
        PostQuitMessage(3);
        return;
    }
    const auto region = stageMap_.GetRotationRegions().front();
    player_->SetRespawnPosition({21, 4.5f, 88});
    player_->Respawn();
    for (int frame = 0; frame < 6; ++frame) {
        InputTestPlayback::Advance(*input_, 0, 0, {});
        UpdateGamePlay();
    }
    const auto beforePlayer = player_->GetPosition();
    const auto beforeCamera = camera_->GetPosition();
    const float beforeFov = camera_->GetFov();
    InputTestPlayback::Advance(*input_, 0, 0, {DIK_F});
    const auto started = std::chrono::steady_clock::now();
    UpdateGamePlay();
    const double dispatchMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    const bool forward = stageRenderer_->IsTurning() && islandTurnCamera_.Active() &&
                         stageMap_.GetCell(56, 4, 86)->isSolid && !stageMap_.GetCell(40, 4, 70)->isSolid;
    const auto &lightVP = lightCamera_->GetViewProjectionMatrix();
    const float duration = IslandTurnMotion::DurationForSize(region.size);
    stageRenderer_->AdvanceRegionTurn(duration * .5f, lightVP);
    InputTestPlayback::Advance(*input_, 0, 0, {});
    UpdateGamePlay();
    const auto middle = camera_->GetPosition(), heldPlayer = player_->GetPosition();
    const bool overview = middle.y > beforeCamera.y + 10 && camera_->GetFov() > beforeFov;
    const bool physicsHeld = heldPlayer.x == beforePlayer.x && heldPlayer.y == beforePlayer.y && heldPlayer.z == beforePlayer.z;
    stageRenderer_->AdvanceRegionTurn(duration, lightVP);
    UpdateGamePlay();
    const auto restored = camera_->GetPosition();
    const bool cameraRestored = !islandTurnCamera_.Active() && std::abs(restored.x - beforeCamera.x) < .01f &&
                                std::abs(restored.y - beforeCamera.y) < .01f &&
                                std::abs(restored.z - beforeCamera.z) < .01f &&
                                std::abs(camera_->GetFov() - beforeFov) < .001f;
    InputTestPlayback::Advance(*input_, 0, 0, {});
    InputTestPlayback::Advance(*input_, 0, 0, {DIK_LSHIFT, DIK_F});
    UpdateGamePlay();
    const bool reverse = stageRenderer_->IsTurning() && stageMap_.GetCell(40, 4, 70)->isSolid &&
                         !stageMap_.GetCell(56, 4, 86)->isSolid;
    stageRenderer_->AdvanceRegionTurn(duration, lightVP);
    InputTestPlayback::Advance(*input_, 0, 0, {});
    UpdateGamePlay();
    const bool sharedBuffers = stageRenderer_->GetActiveInstanceCount() > 1000 &&
                               stageRenderer_->GetIndividualInstanceBufferCount() == 0;
    const bool success = selected && forward && overview && physicsHeld && cameraRestored && reverse && sharedBuffers;
    std::ofstream("../generated/kingdom-review/native-input.json")
        << "{\"success\":" << (success ? "true" : "false") << ",\"selected\":" << (selected ? "true" : "false")
        << ",\"actualFInput\":" << (forward ? "true" : "false") << ",\"overviewCamera\":" << (overview ? "true" : "false")
        << ",\"physicsHeld\":" << (physicsHeld ? "true" : "false")
        << ",\"cameraRestored\":" << (cameraRestored ? "true" : "false")
        << ",\"shiftFReverse\":" << (reverse ? "true" : "false")
        << ",\"durationSeconds\":" << duration << ",\"rotationDispatchCpuMs\":" << dispatchMs
        << ",\"activeInstances\":" << stageRenderer_->GetActiveInstanceCount()
        << ",\"individualBuffers\":" << stageRenderer_->GetIndividualInstanceBufferCount() << "}";
    PostQuitMessage(success ? 0 : 3);
}

// 探索の移動・梯子・衝突判定を実際のPlayerで確認する。
void GameRuntime::VerifyExpeditionPhysics() {
    if (CaptureEnvironment("CG2_EXPEDITION_PHYSICS") == "1") {
        const bool ok = VerifyExpeditionPlayerPhysics("../generated/expedition-review/player-physics.json");
        PostQuitMessage(ok ? 0 : 3);
    }
}

// マウス入力の境界とフォーカス復帰を確認する。
void GameRuntime::VerifyMouseInput() {
    std::filesystem::create_directories("../generated/mouse-look-review");
    const auto name = CaptureEnvironment("CG2_MOUSE_VERIFY_NAME");
    const bool ok = VerifyMouseLook(*winApp_, *player_,
                                    "../generated/mouse-look-review/" + (name.empty() ? "native" : name) + ".json");
    PostQuitMessage(ok ? 0 : 3);
}

// 旧128枚の上限を越えても登録でき、実容量到達時は既存画像とGPU状態を保つことを確認する。
void GameRuntime::VerifyTextureCapacity() {
    const uint32_t white = textureManager_->LoadTexture("Resources/UI/inventory/white.png");
    const size_t beforeAlias = textureManager_->GetTextureCount();
    const uint32_t alias = textureManager_->LoadTexture("Resources\\UI\\inventory\\.\\white.png");
    const bool aliases = white != 0 && alias == white && textureManager_->GetTextureCount() == beforeAlias;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC description{};
    description.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    description.Width = description.Height = 1;
    description.DepthOrArraySize = description.MipLevels = 1;
    description.Format = DXGI_FORMAT_R32_TYPELESS;
    description.SampleDesc.Count = 1;
    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    const HRESULT created = dxCommon_->GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &description,
                                                                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                                                            nullptr, IID_PPV_ARGS(&resource));
    const size_t capacity = textureManager_->GetTextureCapacity();
    bool filled = SUCCEEDED(created) && capacity > 128;
    while (filled && textureManager_->GetTextureCount() < capacity) {
        filled = textureManager_->RegisterExternalTexture(resource.Get()) != 0;
    }
    const size_t count = textureManager_->GetTextureCount();
    const bool fallback = resource && textureManager_->RegisterExternalTexture(resource.Get()) == 0 &&
                          textureManager_->GetTextureCount() == count;
    const bool cachedAtCapacity = textureManager_->LoadTexture("Resources/UI/inventory/white.png") == white;
    const bool ok = aliases && filled && count == capacity && fallback && cachedAtCapacity;
    std::filesystem::create_directories("../generated/code-review");
    std::ofstream("../generated/code-review/texture-capacity.json")
        << "{\"success\":" << ok << ",\"aliasesReuseTexture\":" << aliases << ",\"filledBeyond128\":" << filled
        << ",\"count\":" << count << ",\"capacity\":" << capacity << ",\"overflowUsesDefault\":" << fallback
        << ",\"cachedTextureAtCapacity\":" << cachedAtCapacity << "}";
    PostQuitMessage(ok ? 0 : 3);
}
