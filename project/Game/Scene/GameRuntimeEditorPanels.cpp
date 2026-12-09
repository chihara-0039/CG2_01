#include "GameRuntime.h"
#include "EditorWorkspaceLayout.h"
#include "../Stage/StageEditorLabels.h"
#include "externals/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <iterator>
#include <vector>

#ifndef NDEBUG
namespace {
// ポストエフェクト番号をUI表示名へ変換する。
const char *GetPostEffectShowcaseName(int mode) {
    return PostEffects::Get(mode).name;
}
}

// 編集・テスト・保存への共通入口を、上部に表示する。
void GameRuntime::DrawEditorToolbarImGui(const EditorWorkspaceLayout &layout) {
    const ImGuiIO &io = ImGui::GetIO();
    // Unity風の上部ツールバー。主要モードへ常に同じ位置から移動できる。
    ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, layout.toolbarHeight), ImGuiCond_Always);
    ImGui::Begin("Main Toolbar", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoTitleBar);
    ImGui::TextUnformatted("ステージをつくる");
    ImGui::SameLine();
    if (ImGui::Button("編集に戻る")) {
        if (editorPlayTest_) {
            stageMap_ = backupMap_;
            stageRenderer_->BuildFromStageMap(stageMap_);
            editorPlayTest_ = false;
            stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
        }
        RequestSceneChange(SceneType::StageEditor);
    }
    ImGui::SameLine();
    if (ImGui::Button("テストプレイ")) {
        if (currentMode_ == AppMode::StageEditor) {
            backupMap_ = stageMap_;
            editorPlayTest_ = true;
            playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
            stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
            player_->Respawn();
            blockInventory_.Initialize(0);
            blockInventoryUI_->ResetForStage();
            blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
            bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
            isGoalReached_ = false;
            isGoalBlocked_ = false;
            isGamePaused_ = false;
            RefreshGoalGuideTarget();
            gameplayCameraController_.ResetCamera(camera.get(), player_.get(), stageMap_, 7);
        }
        RequestSceneChange(SceneType::GamePlay);
    }
    ImGui::SameLine();
    if (ImGui::Button("保存・読込")) {
        stageEditorController_.OpenFilePanel();
    }
    ImGui::SameLine();
    if (ImGui::Button("全体を見る")) {
        FrameEditorStage();
    }
    ImGui::SameLine();
    if (ImGui::Button("エフェクト")) {
        RequestSceneChange(SceneType::EffectPreview);
    }
    ImGui::SameLine();
    if (ImGui::Button("アニメーション")) {
        RequestSceneChange(SceneType::SkinningEditor);
    }
    ImGui::SameLine();
    if (ImGui::Button("ゲーム調整")) {
        showAdjustmentEditor_ = !showAdjustmentEditor_;
    }
    ImGui::End();
}

// 左側に、モードに応じたパレットまたは開発ツールを表示する。
void GameRuntime::DrawEditorNavigationImGui(const EditorWorkspaceLayout &layout) {
    const ImGuiIO &io = ImGui::GetIO();
    const bool isStageToolMode = currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay_BlockPlace;
    // 左列はHierarchyとシーン共通設定。
    ImGui::SetNextWindowPos(ImVec2(0, layout.toolbarHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(layout.leftPanelWidth, layout.sidePanelHeight), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(1.0f);
    ImGui::Begin(currentMode_ == AppMode::StageEditor ? "1 選ぶ・置く" : "開発ツール", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    if (currentMode_ == AppMode::StageEditor) {
        stageEditorController_.DrawPalette(stageMap_, stageRenderer_.get(), mapCursor_.get(), player_.get());
    } else {
        ImGui::Text("FPS: %.1f (%.3f ms/f)", io.Framerate, 1000.0f / io.Framerate);
        ImGui::SameLine(layout.leftPanelWidth - 60.0f);
        if (ImGui::Button("Exit", ImVec2(50, 20))) {
            PostQuitMessage(0);
        }
        ImGui::Separator();

        const char *environmentSpeedNames[] = {"1x", "2x", "4x", "8x", "16x"};
        constexpr float environmentSpeedValues[] = {1.0f, 2.0f, 4.0f, 8.0f, 16.0f};
        if (ImGui::Combo("Environment Speed", &environmentTimeScaleIndex_, environmentSpeedNames,
                         IM_ARRAYSIZE(environmentSpeedNames))) {
            environmentTimeScale_ = environmentSpeedValues[environmentTimeScaleIndex_];
        }
        ImGui::TextDisabled("Day/night and weather preview only");
        ImGui::Separator();

        if (ImGui::CollapsingHeader("Hierarchy / Mode", ImGuiTreeNodeFlags_DefaultOpen)) {
            const SceneType selectableScenes[] = {
                SceneType::DebugView,          SceneType::StageEditor,   SceneType::GamePlay,
                SceneType::SkinningEditor,     SceneType::EffectPreview, SceneType::EffectShowcase,
                SceneType::PostEffectShowcase,
            };
            const char *modeNames[] = {"DebugView",     "StageEditor",    "GamePlay",          "SkinningEditor",
                                       "EffectPreview", "EffectShowcase", "PostEffectShowcase"};
            int modeIndex = 0;
            const SceneType currentSceneType = GetCurrentSceneType();
            for (int i = 0; i < static_cast<int>(std::size(selectableScenes)); ++i) {
                if (selectableScenes[i] == currentSceneType) {
                    modeIndex = i;
                    break;
                }
            }
            if (ImGui::Combo("App Mode", &modeIndex, modeNames, IM_ARRAYSIZE(modeNames))) {
                if (modeIndex >= 0 && modeIndex < static_cast<int>(std::size(selectableScenes))) {
                    RequestSceneChange(selectableScenes[modeIndex]);
                }
            }
            if (currentMode_ == AppMode::EffectPreview) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Effect only viewport");
                ImGui::Checkbox("Show Particles", &debugFlags_.showParticles);
            } else {

                ImGui::Checkbox("Show 3D Objects", &debugFlags_.show3DObjects);
                ImGui::Checkbox("Show Terrain", &debugFlags_.showTerrain);
                ImGui::Checkbox("Show Skybox", &debugFlags_.showSkybox);
                ImGui::Checkbox("Show Skybox (Cubemap)", &showSkyboxCubemap_);
                if (currentMode_ == AppMode::DebugView) {
                    ImGui::Checkbox("Show Sprite", &debugFlags_.showSprite);
                }
                ImGui::Checkbox("Show Particles", &debugFlags_.showParticles);
                ImGui::Checkbox("Show Collision Boxes (F3)", &debugFlags_.showCollisionBoxes);
            }
        }

        if (postProcessInitialized_) {
            postProcess_.DrawImGui();
        }

        if (currentMode_ == AppMode::StageEditor &&
            ImGui::CollapsingHeader("External Level", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::TextWrapped("Load a stage JSON exported by Blender or another external tool.");

            // Resources/Levelsへ保存された外部レベルを毎フレーム列挙する。
            // Blenderで新しいJSONを書き出した直後でも、専用の更新操作なしで一覧へ現れる。
            std::vector<std::filesystem::path> externalLevelFiles;
            std::error_code directoryError;
            const std::filesystem::path externalLevelDirectory = "Resources/Levels";
            if (std::filesystem::exists(externalLevelDirectory, directoryError) && !directoryError) {
                for (const auto &entry : std::filesystem::directory_iterator(externalLevelDirectory, directoryError)) {
                    if (directoryError) {
                        break;
                    }
                    if (entry.is_regular_file() && entry.path().extension() == ".json") {
                        externalLevelFiles.push_back(entry.path());
                    }
                }
                std::sort(externalLevelFiles.begin(), externalLevelFiles.end());
            }

            ImGui::TextUnformatted("Saved External Levels:");
            if (ImGui::BeginListBox("##ExternalLevelList", ImVec2(-FLT_MIN, 90.0f))) {
                for (const std::filesystem::path &levelFile : externalLevelFiles) {
                    const std::string levelPath = levelFile.generic_string();
                    const bool selected = levelPath == blenderLevelPath_.data();
                    if (ImGui::Selectable(levelFile.filename().string().c_str(), selected)) {
                        strncpy_s(blenderLevelPath_.data(), blenderLevelPath_.size(), levelPath.c_str(), _TRUNCATE);

                        // 一覧で別ファイルを選んだだけでは読み込まず、Load操作を待つ。
                        blenderStageActive_ = false;
                        if (player_) {
                            player_->SetExternalCollisionBoxes(nullptr);
                        }
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndListBox();
            }

            const bool pathChanged = ImGui::InputText("Level JSON", blenderLevelPath_.data(), blenderLevelPath_.size());
            if (pathChanged && blenderStageActive_) {
                // パスを入力しただけでは読み込まない。次のLoad操作まで現在の外部レベルを外す。
                blenderStageActive_ = false;
                if (player_) {
                    player_->SetExternalCollisionBoxes(nullptr);
                }
            }

            // エディターを終了せず、指定した外部レベルを現在の編集画面へ読み込む。
            if (ImGui::Button("Load in Editor", ImVec2(-FLT_MIN, 0.0f))) {
                LoadBlenderStage(false);
            }

            // 同じファイルを上書きした後、変更検知を待たずに手動で再読込できる。
            if (ImGui::Button("Reload External Level", ImVec2(-FLT_MIN, 0.0f))) {
                LoadBlenderStage(false);
            }

            // 外部レベルを読み込み、そのまま通常ゲームとして開始する。
            if (ImGui::Button("Play External Level", ImVec2(-FLT_MIN, 0.0f))) {
                LoadBlenderStage(true);
            }

            if (blenderStageActive_) {
                // ネイティブのグリッドステージだけを編集したい場合に外部レベルを取り外す。
                if (ImGui::Button("Hide External Level", ImVec2(-FLT_MIN, 0.0f))) {
                    blenderStageActive_ = false;
                    if (player_) {
                        player_->SetExternalCollisionBoxes(nullptr);
                        stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
                    }
                }
            }

            ImGui::TextWrapped("%s", blenderRuntimeLevel_.GetStatus().c_str());
            ImGui::TextDisabled("External changes are detected after loading.");
        }

        if (ImGui::CollapsingHeader("Camera Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Checkbox("Use First-Person Camera", &useFirstPersonCamera_);
            if (currentMode_ == AppMode::StageEditor && ImGui::Button("Frame Stage / Player", ImVec2(-FLT_MIN, 0.0f))) {
                const Vector3 focus = player_ ? player_->GetPosition() : Vector3{8.0f, 1.0f, 8.0f};
                camera->ForceReset(focus, 18.0f, {0.35f, 0.0f, 0.0f});
            }
            if (useFirstPersonCamera_) {
                ImGui::SliderFloat("FPS Yaw", &fpsCameraYaw_, -6.28f, 6.28f);
                ImGui::SliderFloat("FPS Pitch", &fpsCameraPitch_, -1.4f, 1.4f);
            }
            camera->DrawImGui();

            if (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlay_BlockPlace) {
                gameplayCameraController_.SetFov(camera->GetFov());
            }
        }

        if (isStageToolMode) {
            if (ImGui::CollapsingHeader("StageMap Info")) {
                stageMap_.DrawImGui();
            }
            if (ImGui::CollapsingHeader("Cursor Info")) {
                mapCursor_->DrawImGui();
            }
        }
    }
    ImGui::End(); // 左パネルここまで
}

// 下側に、操作ガイド・タイムライン・演出設定を表示する。
void GameRuntime::DrawEditorBottomImGui(const EditorWorkspaceLayout &layout) {
    const ImGuiIO &io = ImGui::GetIO();
    // 下部はシーンビューと同じ幅のコンソール／タイムライン／操作パネル。
    ImGui::SetNextWindowPos(ImVec2(layout.viewportX, io.DisplaySize.y - layout.bottomPanelHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(layout.viewportWidth, layout.bottomPanelHeight), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(1.0f);
    // モードと表示パネルを登録し、利用可能性・見出し・描画を同じ入口で扱う。
    struct Panel {
        AppMode mode;
        void (*draw)(GameRuntime &);
        bool (*available)(GameRuntime &) = nullptr;
        const char *title = "操作・タイムライン";
    };
    static constexpr std::array<Panel, 9> panels{{
        {AppMode::SkinningEditor, [](GameRuntime &game) {
            game.DrawSkinningTimelineImGui();
        }, [](GameRuntime &game) { return static_cast<bool>(game.skinningEditorInitialized_ && game.skinningEditor_.HasPreviewObject()); }},
        {AppMode::EffectPreview, [](GameRuntime &game) {
            game.DrawEffectQuickControlsImGui();
        }},
        {AppMode::GamePlay, [](GameRuntime &game) {
            game.DrawGameplayStatusImGui();
        }, [](GameRuntime &game) { return static_cast<bool>(game.player_); }},
        {AppMode::StageEditor, [](GameRuntime &game) {
            game.DrawStageQuickGuideImGui();
        }, nullptr, "いつでも見られる操作ガイド"},
        {AppMode::GamePlay_BlockPlace, [](GameRuntime &game) {
            game.DrawPlacementStatusImGui();
        }},
        {AppMode::EffectShowcase, [](GameRuntime &game) {
            game.DrawEffectShowcaseStatusImGui();
        }},
        {AppMode::PostEffectShowcase, [](GameRuntime &game) {
            game.DrawPostEffectStatusImGui();
        }},
        {AppMode::StageSelect, [](GameRuntime &game) {
            ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "[ Stage Select ]");
            ImGui::Text("Choose a stage from the center view.");
            ImGui::Text("Only stage selection UI is active in this mode.");
        }},
        {AppMode::DebugView, [](GameRuntime &game) {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ Debug View ]");
            ImGui::Text("General object, terrain, sprite, and particle checks.");

            if (ImGui::CollapsingHeader("Player Settings")) {
                ImGui::SliderFloat("Player Glow", &game.playerGlow_, 0.0f, 5.0f);
                if (game.player_) {
                    game.player_->SetGlow(game.playerGlow_);
                }
                if (game.skinningEditorInitialized_ && game.player_) {
                    game.skinningEditor_.DrawDebugViewAttachmentImGui(game.player_->GetSkinnedObject());
                }
            }

            ImGui::SeparatorText("Debug View Controls");
            ImGui::Text("W/A/S/D or Left Stick : Move");
            ImGui::Text("SPACE or Xbox A       : Jump");
            ImGui::Text("Mouse Drag / Right Stick : Camera");
            ImGui::Text("Mouse Wheel / Triggers   : Zoom");

            if (ImGui::CollapsingHeader("Environment Map", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::SliderFloat("Debug Objects", &game.debugObjectEnvironmentCoefficient_, 0.0f, 1.0f);
                ImGui::SliderFloat("Terrain", &game.terrainEnvironmentCoefficient_, 0.0f, 1.0f);
                ImGui::SliderFloat("Player", &game.playerEnvironmentCoefficient_, 0.0f, 1.0f);

                for (auto &obj : game.objectList) {
                    if (obj) {
                        obj->SetEnvironmentCoefficient(game.debugObjectEnvironmentCoefficient_);
                    }
                }
                if (game.terrainObject_) {
                    game.terrainObject_->SetEnvironmentCoefficient(game.terrainEnvironmentCoefficient_);
                }
                if (game.player_) {
                    game.player_->SetEnvironmentCoefficient(game.playerEnvironmentCoefficient_);
                }
            }
        }},
    }};
    const auto panel = std::find_if(panels.begin(), panels.end(), [&](const auto &entry) { return entry.mode == currentMode_; });
    ImGui::Begin(panel != panels.end() ? panel->title : "操作・タイムライン", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

    if (panel != panels.end() && (!panel->available || panel->available(*this))) {
        panel->draw(*this);
    } else {
        ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ Application Status ]");
        ImGui::Text("No mode-specific tools.");
    }

    ImGui::End(); // 下パネルここまで
}

// アニメーション編集のタイムラインとアセットを表示する。
void GameRuntime::DrawSkinningTimelineImGui() {

    if (ImGui::BeginTabBar("SkinningBottomTabs")) {
        if (ImGui::BeginTabItem("Timeline")) {
            skinningEditor_.DrawImGuiTimeline();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Assets")) {
            skinningEditor_.DrawAssetBrowserPanel(player_.get(), models[2].get());
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

// エフェクトの確認・プリセット・細部調整を表示する。
void GameRuntime::DrawEffectQuickControlsImGui() {

    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "[ Effect Preview ]");
    ImGui::Text("Effect Type: %s", effectPreviewStormMode_ ? "Tempest Storm" : "Hit Effect");
    ImGui::Text("Editor controls are on the right panel.");
    ImGui::Text("SPACE / H : Trigger Saber Hit");
    ImGui::Text("Saved preset: %s", effectPresetNameBuffer_.data());
    ImGui::Text("GPU Sphere: %s", effectPreviewShowGPUParticleSphere_ ? "ON" : "OFF");
    if (ImGui::Button("Trigger Saber Hit", ImVec2(180, 24)) && particleManager) {
        EmitEffectPreviewBurst();
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Particles", ImVec2(140, 24)) && particleManager) {
        particleManager->ClearParticles();
    }
}

// プレイ中の操作とゴールの状態を表示する。
void GameRuntime::DrawGameplayStatusImGui() {

    ImGui::Columns(2, "GameplayColumns", false);

    ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ Game Controls & Objective ]");
    ImGui::Text("A / D : Move Left / Right");
    ImGui::Text("SPACE : Jump");
    ImGui::Text("Xbox A: Jump / Confirm Clear");
    ImGui::Text("B     : Block Inventory");
    ImGui::Text("ESC   : Return to Stage Select");
    ImGui::Separator();
    ImGui::Text("Objective: Collect every bubble, then reach the Goal!");
    const int collectedCount = bubblePickupController_.GetCollectedCount();
    const int totalPickupCount = bubblePickupController_.GetTotalPickupCount();
    const int remainingPickupCount = bubblePickupController_.GetRemainingPickupCount();
    ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Bubbles: %d / %d", collectedCount, totalPickupCount);

    ImGui::NextColumn();
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "[ Player Debug ]");
    Vector3 playerPosition = player_->GetPosition();
    ImGui::Text("Pos: X:%.2f Y:%.2f Z:%.2f", playerPosition.x, playerPosition.y, playerPosition.z);
    if (isGoalReached_) {
        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.2f, 1.0f), "STAGE CLEAR!");
        ImGui::Text("Press SPACE / Xbox A to continue.");
    } else if (isGoalBlocked_) {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.15f, 1.0f), "GOAL LOCKED!");
        ImGui::Text("Collect %d more bubble%s.", remainingPickupCount, remainingPickupCount == 1 ? "" : "s");
    } else if (bubblePickupController_.AreAllPickupsCollected()) {
        ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.5f, 1.0f), "Goal unlocked!");
        ImGui::Text("Status: Reach the star Goal");
    } else {
        ImGui::Text("Status: Collect %d more bubble%s", remainingPickupCount, remainingPickupCount == 1 ? "" : "s");
    }
    ImGui::Columns(1);
}

// ステージ編集の操作と現在の選択を表示する。
void GameRuntime::DrawStageQuickGuideImGui() {

    ImGui::Columns(2, "StageQuickGuide", false);
    ImGui::TextColored({.55f, .83f, 1, 1}, "場所を選ぶ → 置く → 保存 → テストプレイ");
    ImGui::TextWrapped("WASD：場所   Q/E：高さ   R：向きを変える");
    ImGui::TextWrapped("Enter / Space：置く   Delete：消す   F：カーソルを見る");
    ImGui::NextColumn();
    const auto cursor = mapCursor_->GetIndex();
    ImGui::Text("選択中：%s", StageEditorLabels::Name(stageEditorController_.GetSelectedBlockType()));
    ImGui::Text("カーソル：横 %d / 高さ %d / 奥行 %d", cursor.x, cursor.y, cursor.z);
    ImGui::TextWrapped("カメラ I/K：前後 J/L：見回す U/O：上下   Shift：速く移動");
    ImGui::Columns(1);
}

// ブロック配置中の操作と選択状態を表示する。
void GameRuntime::DrawPlacementStatusImGui() {

    ImGui::Columns(2, "BlockPlaceColumns", false);

    ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[ Block Placement ]");
    ImGui::Text("W/A/S/D : Move Cursor");
    ImGui::Text("Q/E     : Cursor Up/Down");
    ImGui::Text("ENTER   : Place Block");
    ImGui::Text("R       : Rotate Block");
    ImGui::Text("ESC / B : Cancel");

    ImGui::NextColumn();
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "[ Placement State ]");
    const Int3 &cursor = mapCursor_->GetIndex();
    ImGui::Text("Cursor: X:%d Y:%d Z:%d", cursor.x, cursor.y, cursor.z);
    if (blockInventoryUI_) {
        ImGui::Text("Selected: %s", BlockTypeToString(blockInventoryUI_->GetSelectedBlockType()));
    }
    ImGui::Text("Rotation Y: %.1f deg", placeRotationY_ * 57.29578f);
    ImGui::Columns(1);
}

// エフェクト展示の選択と再生状態を表示する。
void GameRuntime::DrawEffectShowcaseStatusImGui() {

    const auto &showcaseNames = effectShowcaseController_.GetPresetNames();
    const int presetCount = static_cast<int>(showcaseNames.size());
    const int safeIndex =
        presetCount > 0 ? std::clamp(effectShowcaseController_.GetSelectedIndex(), 0, presetCount - 1) : 0;
    const char *presetName = presetCount > 0 ? showcaseNames[safeIndex].c_str() : "No showcase presets";

    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "[ Effect Showcase ]");
    ImGui::Text("Preset: %02d / %02d  %s", presetCount > 0 ? safeIndex + 1 : 0, presetCount, presetName);
    ImGui::Text("LEFT / RIGHT : Select    SPACE : Replay    A : Auto Play [%s]    TAB : Game",
                effectShowcaseController_.IsAutoPlayEnabled() ? "ON" : "OFF");
    ImGui::Text("MMB Drag : Orbit    Shift + MMB : Pan    Mouse Wheel : Zoom");
}

// ポストエフェクトの展示状態と操作を表示する。
void GameRuntime::DrawPostEffectStatusImGui() {

    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.36f, 1.0f), "[ PostEffect Showcase ]");
    ImGui::Text("Current: %s", GetPostEffectShowcaseName(postProcess_.GetPostEffectMode()));
    ImGui::Text("1 Grayscale / 2 Vignetting / 3 Smoothing / 4-0 Extra PostEffects");
    ImGui::Text("Particle showcase effects are disabled in this mode.");
}

#endif
