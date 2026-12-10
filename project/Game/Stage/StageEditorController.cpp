#include "../Scene/EditorWorkspaceLayout.h"
#include "StageEditorLabels.h"
#include "TerrainMaterialCatalog.h"
#include "StageEditorController.h"
#include "../Environment/WeatherPresetManager.h"
#include "RotationIsland.h"
#include <fstream>
#include <algorithm>
#include <cmath>
#include <algorithm>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// マップの読み込み成功後だけ、描画とプレイヤー開始位置を更新する。
bool StageEditorController::LoadStage(StageMap &map, StageRenderer *renderer, Player *player, const std::string &path) {
    if (!map.LoadFromFile(path)) {
        stageSizeStatus_ = "読み込めませんでした。今のステージはそのまま残っています。";
        return false;
    }
    stageSizeStatus_ = "ステージを開きました。";
    rotationEditingRegion_ = -1;
    if (renderer) {
        renderer->BuildFromStageMap(map);
    }
    ResetPlayerToStartCell(map, player);
    return true;
}

// ステージ編集を準備し、初期値と必要なリソースを設定する。
void StageEditorController::Initialize() {
    LoadCampaignSequence();
    // ブロック表示スケールの初期化
    editorBlockScale_ = {1.0f, 1.0f, 1.0f};
    editorUniformBlockScale_ = 1.0f;

    selectedStageIndex_ = -1;
    selectedBlockType_ = BlockType::Ground;
    bubbleInsideBlockType_ = BlockType::Wall;
    selectedCustomPartSlot_ = 1;
    bubbleInsideCustomSlot_ = 0;
    selectedTimedGroupId_ = 1;
    selectedTimedOrderId_ = 0;

    // ドアのペアリング状態の初期化
    isWaitingForSecondDoor_ = false;
    firstDoorIndex_ = {-1, -1, -1};

    // 保存済みのステージ一覧をスキャン・更新
    RefreshStageList();
}

// Resources/Stages フォルダ内のステージファイル（.txt）一覧を再取得・更新します。
void StageEditorController::RefreshStageList() {
    stageFiles_.clear();
    // ステージファイルの格納ディレクトリ
    std::string path = "Resources/Stages/";

    // ディレクトリが存在しない場合は自動作成
    if (!std::filesystem::exists(path)) {
        std::filesystem::create_directories(path);
    }

    // フォルダ内の .txt ファイルを列挙してリストに格納（拡張子を除くファイル名）
    for (const auto &entry : std::filesystem::directory_iterator(path)) {
        if (entry.path().extension() == ".txt") {
            stageFiles_.push_back(entry.path().stem().string());
        }
    }
}

// ステージマップ全体を走査し、プレイヤースタートブロック（PlayerStart）の位置へプレイヤーをリセットします。
void StageEditorController::ResetPlayerToStartCell(StageMap &stageMap, Player *player) {
    if (!player) {
        return;
    }

    bool foundStart = false;

    // ステージマップ全体を走査して、PlayerStart ブロックを探す
    for (int y = 0; y < stageMap.GetHeight(); ++y) {
        for (int z = 0; z < stageMap.GetDepth(); ++z) {
            for (int x = 0; x < stageMap.GetWidth(); ++x) {
                const MapCell *cell = stageMap.GetCell(x, y, z);

                // PlayerStart ブロックが見つかった場合、プレイヤーの位置とリスポーン位置を設定する
                if (cell && cell->type == BlockType::PlayerStart) {
                    Engine::Vector3 startPos = {static_cast<float>(x), static_cast<float>(y) - 0.5f,
                                                static_cast<float>(z)};

                    player->SetPosition(startPos);
                    player->SetRespawnPosition(startPos);

                    foundStart = true;
                    break;
                }
            }
            if (foundStart) {
                break;
            }
        }

        // PlayerStart ブロックが見つかった場合、外側のループも抜ける
        if (foundStart) {
            break;
        }
    }

    // PlayerStart ブロックが見つからなかった場合、デフォルト位置にリセットする
    if (!foundStart) {
        Engine::Vector3 defaultPos = {0.0f, 1.5f, 0.0f};

        player->SetPosition(defaultPos);
        player->SetRespawnPosition(defaultPos);
    }
}

// 現在のカーソル位置に対して、選択中のブロック（またはドアのペアリング）を配置・適用します。
void StageEditorController::HandleCursorInput(Engine::Input *input, StageMap &stageMap, MapCursor *mapCursor,
                                              Engine::LightCamera *lightCamera, Engine::Camera *camera) {
    if (!input || !mapCursor || !lightCamera || !camera) {
        return;
    }
#ifdef USE_IMGUI
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureKeyboard) {
        return;
    }
#endif

    const float cameraRotY = camera->GetRotation().y;

    // 入力方向ベクトル
    int inputX = 0;
    int inputZ = 0;

    if (RepeatKey(input, DIK_A)) {
        inputX -= 1;
    }
    if (RepeatKey(input, DIK_D)) {
        inputX += 1;
    }
    if (RepeatKey(input, DIK_W)) {
        inputZ += 1;
    }
    if (RepeatKey(input, DIK_S)) {
        inputZ -= 1;
    }

    // コントローラーでも配置カーソルを移動できるようにする。
    // 左スティックと方向パッドを水平移動、LB/RBを上下移動に割り当てる。
    const auto &gamePad = input->GetGamePadState();
    auto repeatControllerInput = [](bool isHeld, int &holdFrame) {
        if (!isHeld) {
            holdFrame = 0;
            return false;
        }

        const bool shouldMove = holdFrame == 0 || (holdFrame >= 20 && ((holdFrame - 20) % 5 == 0));
        ++holdFrame;
        return shouldMove;
    };

    int controllerX = 0;
    int controllerZ = 0;
    if (gamePad.connected) {
        if ((gamePad.buttons & XINPUT_GAMEPAD_DPAD_LEFT) != 0 || gamePad.leftStickX < -0.55f) {
            controllerX -= 1;
        }
        if ((gamePad.buttons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0 || gamePad.leftStickX > 0.55f) {
            controllerX += 1;
        }
        if ((gamePad.buttons & XINPUT_GAMEPAD_DPAD_UP) != 0 || gamePad.leftStickY > 0.55f) {
            controllerZ += 1;
        }
        if ((gamePad.buttons & XINPUT_GAMEPAD_DPAD_DOWN) != 0 || gamePad.leftStickY < -0.55f) {
            controllerZ -= 1;
        }
    }

    if (repeatControllerInput(controllerX != 0 || controllerZ != 0, controllerMoveHoldFrame_)) {
        inputX += controllerX;
        inputZ += controllerZ;
    }

    if (inputX != 0 || inputZ != 0) {
        // カメラの回転に基づいて移動ベクトルを計算
        float moveX = (float)inputX * std::cos(cameraRotY) + (float)inputZ * std::sin(cameraRotY);
        float moveZ = -(float)inputX * std::sin(cameraRotY) + (float)inputZ * std::cos(cameraRotY);

        // グリッド移動なので、絶対値が大きい方の軸へ移動する
        int dx = 0;
        int dz = 0;
        if (std::abs(moveX) > std::abs(moveZ)) {
            dx = moveX > 0.0f ? 1 : -1;
        } else {
            dz = moveZ > 0.0f ? 1 : -1;
        }

        mapCursor->Move(dx, 0, dz, stageMap);
    }

    if (RepeatKey(input, DIK_Q)) {
        mapCursor->Move(0, 1, 0, stageMap);
    }
    if (RepeatKey(input, DIK_E)) {
        mapCursor->Move(0, -1, 0, stageMap);
    }

    int controllerY = 0;
    if (gamePad.connected) {
        if ((gamePad.buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0) {
            controllerY += 1;
        }
        if ((gamePad.buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0) {
            controllerY -= 1;
        }
    }
    if (repeatControllerInput(controllerY != 0, controllerVerticalHoldFrame_)) {
        mapCursor->Move(0, controllerY, 0, stageMap);
    }
    // 移動後のカーソル位置や描画用行列を更新
    mapCursor->Update(lightCamera->GetViewProjectionMatrix());
}

// IJKL / UO キーによるエディタカメラの平行移動・回転
void StageEditorController::HandleCameraInput(Engine::Input *input, Engine::Camera *camera) {
    if (!input || !camera) {
        return;
    }
#ifdef USE_IMGUI
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureKeyboard) {
        return;
    }
#endif
    Engine::Vector3 rotation = camera->GetRotation();
    Engine::Vector3 position = camera->GetPosition();
    const float moveSpeed = (input->PushKey(DIK_LSHIFT) || input->PushKey(DIK_RSHIFT)) ? 1.6f : 0.2f;

    // IJKL / UO キーによるエディタカメラの平行移動・回転
    if (input->PushKey(DIK_J)) {
        rotation.y += 0.02f;
    }
    if (input->PushKey(DIK_L)) {
        rotation.y -= 0.02f;
    }
    if (input->PushKey(DIK_I)) {
        position.z += moveSpeed;
    }
    if (input->PushKey(DIK_K)) {
        position.z -= moveSpeed;
    }
    if (input->PushKey(DIK_U)) {
        position.y += moveSpeed;
    }
    if (input->PushKey(DIK_O)) {
        position.y -= moveSpeed;
    }

    camera->SetRotation(rotation);
    camera->SetPosition(position);
}

// エディタモードにおける毎フレームの更新処理（キー入力、配置・削除判定など）を行います。
void StageEditorController::Update(Engine::Input *input, StageMap &stageMap, StageRenderer *stageRenderer,
                                   MapCursor *mapCursor, Engine::LightCamera *lightCamera, Player *player,
                                   Engine::Camera *camera) {
    if (!input) {
        return;
    }
    if (camera && mapCursor && focusCursorRequested_) {
        const auto index = mapCursor->GetIndex();
        camera->SetPosition(
            {static_cast<float>(index.x), static_cast<float>(index.y) + 12.0f, static_cast<float>(index.z) - 18.0f});
        camera->SetRotation({0.588f, 0.0f, 0.0f});
        focusCursorRequested_ = false;
    }
#ifdef USE_IMGUI
    if (ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureKeyboard) {
        return;
    }
#endif
    if (input->TriggerKey(DIK_F)) {
        focusCursorRequested_ = true;
    }

    // 長押しフレームの更新
    if (input->PushKey(DIK_RETURN) || input->PushKey(DIK_SPACE) || input->PushKey(DIK_DELETE) ||
        input->PushKey(DIK_A) || input->PushKey(DIK_D) || input->PushKey(DIK_W) || input->PushKey(DIK_S) ||
        input->PushKey(DIK_Q) || input->PushKey(DIK_E)) {
        holdFrame_++;
    } else {
        holdFrame_ = 0;
    }

    // 3. ブロック配置 (Enter)
    if (input->TriggerKey(DIK_RETURN) || RepeatKey(input, DIK_RETURN, 20, 5) || input->TriggerKey(DIK_SPACE) ||
        RepeatKey(input, DIK_SPACE, 20, 5)) {
        ApplyPlacement(stageMap, stageRenderer, mapCursor, player);
    }

    // 4. ブロック削除 (Delete)
    if (input->TriggerKey(DIK_DELETE) || RepeatKey(input, DIK_DELETE, 20, 5)) {
        if (mapCursor) {
            stageMap.RemoveBlock(mapCursor->GetIndex());
            if (stageRenderer) {
                stageRenderer->BuildFromStageMap(stageMap);
            }
        }
    }
    // 1. カーソル操作 (WASD / QE)
    HandleCursorInput(input, stageMap, mapCursor, lightCamera, camera);

    // 2. エディタカメラ操作 (IJKL / UO)
    HandleCameraInput(input, camera);

    // 5. ブロック回転 (Rキー)
    if (input->TriggerKey(DIK_R)) {
        if (mapCursor) {
            const Int3 &cursor = mapCursor->GetIndex();
            const MapCell *cell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);
            if (cell && cell->type != BlockType::None) {
                stageMap.EditCell(cursor, [](MapCell &value) { value.rotationY += 1.5708f; });
                if (stageRenderer) {
                    stageRenderer->BuildFromStageMap(stageMap);
                }
            }
        }
    }
}

// ImGui によるエディタ用パネル（セーブロード、設定、ツールバー）を描画します。
void StageEditorController::DrawImGui(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor,
                                      Player *player) {
#ifdef USE_IMGUI
    const auto display = ImGui::GetIO().DisplaySize;
    const auto layout = EditorWorkspaceLayout::Make(display.x, display.y, true);
    ImGui::SetNextWindowPos({display.x - layout.rightPanelWidth, layout.toolbarHeight}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({layout.rightPanelWidth, layout.sidePanelHeight}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(1);
    ImGui::Begin("ステージの設定", nullptr,
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse);
    ImGui::TextColored({.55f, .83f, 1, 1}, "保存して、何度でも試そう");
    ImGui::Text("広さ  %d × %d × %d マス", stageMap.GetWidth(), stageMap.GetHeight(), stageMap.GetDepth());
    ImGui::Separator();
    if (ImGui::BeginTabBar("StageSettingsTabs")) {
        const auto fileFlags = showFilesRequested_ ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (ImGui::BeginTabItem("ファイル", nullptr, fileFlags)) {
            DrawFilesPanel(stageMap, stageRenderer, mapCursor, player);
            DrawPlaylistPanel(stageMap, stageRenderer, player);
            ImGui::EndTabItem();
        }
        showFilesRequested_ = false;
        if (ImGui::BeginTabItem("回転")) {
            DrawRotationPanel(stageMap, stageRenderer, mapCursor);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("パーツ")) {
            DrawPartsPanel(stageMap, stageRenderer);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("環境")) {
            DrawAppearancePanel(stageMap, stageRenderer);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
#endif
}

// 制作の入口となるパレットと、選んだ物に必要な設定だけを表示する。
void StageEditorController::DrawPalette(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor,
                                        Player *player) {
#ifdef USE_IMGUI
    DrawEditorToolbar(stageMap, stageRenderer, mapCursor, player);
    DrawBlockSettings(stageMap);
#endif
}

// ステージの保存・読込と、必要なときだけ使う広さの変更を表示する。
void StageEditorController::DrawFilesPanel(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor,
                                           Player *player) {
#ifdef USE_IMGUI
    if (!stageSizeStatus_.empty()) {
        ImGui::TextWrapped("%s", stageSizeStatus_.c_str());
    }
    ImGui::TextColored({.55f, .83f, 1, 1}, "3 作ったステージを保存する");
    {
        ImGui::InputText("保存する名前", newStageName_, IM_ARRAYSIZE(newStageName_));
        // 新規保存ボタン
        if (ImGui::Button("別名で保存する")) {
            const std::string name(newStageName_);
            const std::string path = "Resources/Stages/" + name + ".txt";
            if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name == "." || name == "..") {
                stageSizeStatus_ = "名前には / や \\ などの記号を使えません。";
            } else if (std::filesystem::exists(path)) {
                stageSizeStatus_ = "同じ名前があります。別の名前なら両方を残せます。";
            } else {
                stageMap.SaveToFile(path);
                RefreshStageList();
                stageSizeStatus_ = "別のステージとして保存しました。";
            }
        }

        ImGui::Separator();
        ImGui::Text("保存したステージ");
        // 保存されているステージファイルの一覧をリストボックス表示
        if (ImGui::BeginListBox("##StageList", ImVec2(-FLT_MIN, 100))) {
            for (int n = 0; n < (int)stageFiles_.size(); n++) {
                const bool isSelected = (selectedStageIndex_ == n);
                if (ImGui::Selectable(stageFiles_[n].c_str(), isSelected)) {
                    selectedStageIndex_ = n;
                }
            }
            ImGui::EndListBox();
        }

        // リストから選択されているステージに対するアクション（ロード・上書き・削除）
        if (selectedStageIndex_ != -1 && selectedStageIndex_ < (int)stageFiles_.size()) {
            std::string fullPath = "Resources/Stages/" + stageFiles_[selectedStageIndex_] + ".txt";
            const float fileActionWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
            if (ImGui::Button("選んだステージを開く", {-FLT_MIN, 34})) {
                LoadStage(stageMap, stageRenderer, player, fullPath);
            }
            if (ImGui::Button("上書き保存", {fileActionWidth, 34})) {
                ImGui::OpenPopup("上書き保存の確認");
            }
            if (ImGui::BeginPopupModal("上書き保存の確認", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextWrapped("選んだファイルへ、今の編集内容を保存します。");
                if (ImGui::Button("保存する")) {
                    stageMap.SaveToFile(fullPath);
                    stageSizeStatus_ = "上書き保存しました。";
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("やめる")) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(0.0f, 0.6f, 0.6f));
            if (ImGui::Button("ファイルを削除", {fileActionWidth, 34})) {
                ImGui::OpenPopup("ファイル削除の確認");
            }
            if (ImGui::BeginPopupModal("ファイル削除の確認", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextWrapped("選んだ保存ファイルを削除します。この操作は取り消せません。");
                if (ImGui::Button("削除する")) {
                    std::filesystem::remove(fullPath);
                    RefreshStageList();
                    selectedStageIndex_ = -1;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("やめる")) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            ImGui::PopStyleColor();
        }
        // ステージ一覧を再スキャンするボタン
        if (ImGui::Button("一覧を更新")) {
            RefreshStageList();
        }
        if (ImGui::CollapsingHeader("広さ・新規作成・カーソル（詳細）")) {
            ImGui::Text("広さを変える・まっさらなステージを作る");
            ImGui::Text("今の広さ：横 %d × 高さ %d × 奥行 %d", stageMap.GetWidth(), stageMap.GetHeight(),
                        stageMap.GetDepth());
            const char *styleNames[] = {"Auto", "Classic", "Miniature"};
            int styleIndex = stageMap.GetVisualStyle() == "Miniature" ? 2
                             : stageMap.GetVisualStyle() == "Classic" ? 1
                                                                      : 0;
            if (ImGui::Combo("見た目の方式", &styleIndex, styleNames, 3)) {
                stageMap.SetVisualStyle(styleNames[styleIndex]);
                if (stageRenderer) {
                    stageRenderer->BuildFromStageMap(stageMap);
                }
            }
            if (ImGui::Button("今の広さを使う")) {
                newStageWidth_ = stageMap.GetWidth();
                newStageHeight_ = stageMap.GetHeight();
                newStageDepth_ = stageMap.GetDepth();
            }
            if (ImGui::Button("64 x 16 x 64")) {
                newStageWidth_ = 64;
                newStageHeight_ = 16;
                newStageDepth_ = 64;
            }
            if (ImGui::Button("128 x 32 x 128")) {
                newStageWidth_ = 128;
                newStageHeight_ = 32;
                newStageDepth_ = 128;
            }
            if (ImGui::Button("256 x 16 x 256")) {
                newStageWidth_ = 256;
                newStageHeight_ = 16;
                newStageDepth_ = 256;
            }

            ImGui::InputInt("横幅 X", &newStageWidth_);
            ImGui::InputInt("高さ Y", &newStageHeight_);
            ImGui::InputInt("奥行 Z", &newStageDepth_);

            // std::max は Windows の max マクロと衝突することがあるので使わない
            if (newStageWidth_ < 1) {
                newStageWidth_ = 1;
            }
            if (newStageHeight_ < 1) {
                newStageHeight_ = 1;
            }
            if (newStageDepth_ < 1) {
                newStageDepth_ = 1;
            }

            // 新しい空のステージを作成するボタン
            const bool validSize = StageMap::IsValidSize(newStageWidth_, newStageHeight_, newStageDepth_);
            ImGui::TextWrapped("各方向256マスまで。大きなステージはメモリを多く使います。");
            if (validSize) {
                ImGui::Text("マップのメモリ目安：%.1f MiB", static_cast<double>(newStageWidth_) * newStageHeight_ *
                                                                newStageDepth_ * sizeof(MapCell) / (1024.0 * 1024.0));
            }
            ImGui::BeginDisabled(!validSize);
            if (ImGui::Button("今のブロックを残して広げる")) {
                if (stageMap.Expand(newStageWidth_, newStageHeight_, newStageDepth_)) {
                    if (stageRenderer) {
                        stageRenderer->BuildFromStageMap(stageMap);
                    }
                    stageSizeStatus_ = "ブロックとパーツを残して広げました。別名保存なら元のステージも残せます。";
                } else {
                    stageSizeStatus_ =
                        "小さくする変更や、メモリ不足のため変更できませんでした。元のステージは残っています。";
                }
            }
            if (ImGui::Button("まっさらなステージを作る")) {
                ImGui::OpenPopup("新規作成の確認");
            }
            ImGui::EndDisabled();
            if (ImGui::BeginPopupModal("新規作成の確認", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextWrapped(
                    "編集中のステージが新しくなります。残したい内容は先に保存してください。保存済みファイルは変更しません。");
                if (ImGui::Button("新規作成する")) {
                    stageMap.Initialize(newStageWidth_, newStageHeight_, newStageDepth_);

                    // 新しいステージを作成したら、ステージレンダラーを更新して表示する
                    if (stageRenderer) {
                        stageRenderer->BuildFromStageMap(stageMap);
                    }

                    ResetPlayerToStartCell(stageMap, player);
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("やめる")) {
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
            if (!stageSizeStatus_.empty()) {
                ImGui::TextWrapped("%s", stageSizeStatus_.c_str());
            }
            if (mapCursor) {
                const auto current = mapCursor->GetIndex();
                ImGui::Text("カーソル：%d, %d, %d", current.x, current.y, current.z);
                ImGui::InputInt3("移動先 X / Y / Z", cursorTarget_);
                if (ImGui::Button("指定した場所へカーソルを移動")) {
                    mapCursor->SetIndex({cursorTarget_[0], cursorTarget_[1], cursorTarget_[2]}, stageMap);
                    focusCursorRequested_ = true;
                }
                ImGui::SameLine();
                if (ImGui::Button("今のカーソル位置を入れる")) {
                    cursorTarget_[0] = current.x;
                    cursorTarget_[1] = current.y;
                    cursorTarget_[2] = current.z;
                }
                if (ImGui::Button("カーソルの場所を見る [ F ]")) {
                    focusCursorRequested_ = true;
                }
                ImGui::TextWrapped("カメラは I/K で前後、J/L で見回し、U/O で上下。Shiftで速く動きます。");
            }

            // 保存されているステージファイルの一覧を表示
        }
    }

#endif
}

// 回転する島の範囲・台座・プレビューを設定する。
void StageEditorController::DrawRotationPanel(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor) {
#ifdef USE_IMGUI
    if (ImGui::CollapsingHeader("回転する島の設定", ImGuiTreeNodeFlags_DefaultOpen)) {
        static int regionOrigin[2] = {11, 8}, regionSize = 9, control[3] = {8, 2, 12}, alternate[3] = {-1, -1, -1};
        int &editingRegion = rotationEditingRegion_;
        ImGui::TextWrapped(
            "四角い範囲を90度回せます。台座は回転範囲の外に置きます。ゲーム中は台座の近くでF、Shift+Fで逆回転。");
        ImGui::Text("一辺は3～%dマスの奇数です。建物や広場もまとめて回せます。", StageMap::kMaxRotationSize);
        const ImVec2 mapOrigin = ImGui::GetCursorScreenPos();
        const float scale = (std::min)(250.0f / stageMap.GetWidth(), 140.0f / stageMap.GetDepth());
        const ImVec2 mapEnd{mapOrigin.x + stageMap.GetWidth() * scale, mapOrigin.y + stageMap.GetDepth() * scale};
        auto *diagram = ImGui::GetWindowDrawList();
        diagram->AddRectFilled(mapOrigin, mapEnd, IM_COL32(21, 38, 48, 255));
        for (int z = 0; z < stageMap.GetDepth(); ++z) {
            for (int x = 0; x < stageMap.GetWidth(); ++x) {
                const auto *c = stageMap.GetCell(x, 1, z);
                if (c && c->type != BlockType::None) {
                    diagram->AddRectFilled({mapOrigin.x + x * scale, mapOrigin.y + z * scale},
                                           {mapOrigin.x + (x + 1) * scale, mapOrigin.y + (z + 1) * scale},
                                           IM_COL32(112, 154, 147, 255));
                }
            }
        }
        for (const auto &r : stageMap.GetRotationRegions()) {
            diagram->AddRect({mapOrigin.x + r.x * scale, mapOrigin.y + r.z * scale},
                             {mapOrigin.x + (r.x + r.size) * scale, mapOrigin.y + (r.z + r.size) * scale},
                             IM_COL32(255, 194, 82, 255), 0, 0, 2);
            for (const auto &c : {r.control, r.alternate}) {
                if (c.x >= 0) {
                    diagram->AddCircleFilled({mapOrigin.x + (c.x + .5f) * scale, mapOrigin.y + (c.z + .5f) * scale}, 3,
                                             IM_COL32(255, 235, 145, 255));
                }
            }
        }
        ImGui::Dummy({mapEnd.x - mapOrigin.x, mapEnd.y - mapOrigin.y});
        ImGui::TextUnformatted("島の左下 X / Z");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt2("##島の左下 X / Z", regionOrigin);
        ImGui::TextUnformatted("島の一辺（奇数）");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt("##島の一辺（奇数）", &regionSize);
        ImGui::TextUnformatted("台座 X / Y / Z");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt3("##台座 X / Y / Z", control);
        ImGui::TextUnformatted("反対側の台座（-1なら無し）");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputInt3("##反対側の台座（-1なら無し）", alternate);
        if (ImGui::Button(editingRegion < 0 ? "回転する島を追加" : "島の設定を反映")) {
            const RotationRegion definition{regionOrigin[0],
                                            regionOrigin[1],
                                            regionSize,
                                            {control[0], control[1], control[2]},
                                            {alternate[0], alternate[1], alternate[2]}};
            if (editingRegion < 0 ? stageMap.AddRotationRegion(definition)
                                  : stageMap.UpdateRotationRegion(editingRegion, definition)) {
                stageSizeStatus_ = "島の設定を反映しました。別名保存なら元のステージも残せます。";
                editingRegion = -1;
            } else {
                stageSizeStatus_ = "範囲の重なりと台座の場所を確認してください。";
            }
        }
        if (editingRegion >= 0 && ImGui::Button("島の編集をやめる")) {
            editingRegion = -1;
        }
        for (int i = 0; i < static_cast<int>(stageMap.GetRotationRegions().size()); ++i) {
            const auto r = stageMap.GetRotationRegions()[i];
            ImGui::PushID(i);
            ImGui::Text("島%d：X%d Z%d / %dマス　台座 %d,%d,%d", i + 1, r.x, r.z, r.size, r.control.x, r.control.y,
                        r.control.z);
            if (ImGui::Button("この島を編集")) {
                editingRegion = i;
                regionOrigin[0] = r.x;
                regionOrigin[1] = r.z;
                regionSize = r.size;
                control[0] = r.control.x;
                control[1] = r.control.y;
                control[2] = r.control.z;
                alternate[0] = r.alternate.x;
                alternate[1] = r.alternate.y;
                alternate[2] = r.alternate.z;
            }
            if (ImGui::Button("この島を見る") && mapCursor) {
                mapCursor->SetIndex({r.x + r.size / 2, 2, r.z + r.size / 2}, stageMap);
                focusCursorRequested_ = true;
            }
            if (ImGui::Button("右へ90度回して見る")) {
                if (RotationIsland::Apply(stageMap, {-100, -100, -100}, false, r) && stageRenderer) {
                    stageRenderer->BuildFromStageMap(stageMap);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("左へ90度回して見る")) {
                if (RotationIsland::Apply(stageMap, {-100, -100, -100}, true, r) && stageRenderer) {
                    stageRenderer->BuildFromStageMap(stageMap);
                }
            }
            ImGui::PopID();
        }
        if (ImGui::Button("最後の島の設定を外す")) {
            stageMap.RemoveLastRotationRegion();
            editingRegion = -1;
        }
        ImGui::TextWrapped(
            "回して見ると地形も変わります。元に戻すときは逆向きに回してください。範囲内のパーツも一緒に回ります。");
    }
    // --- ステージの保存・読み込み管理 UI ---
#endif
}

// 空・天候・光と描画の詳細を一つのタブへまとめる。
void StageEditorController::DrawAppearancePanel(StageMap &stageMap, StageRenderer *stageRenderer) {
#ifdef USE_IMGUI
    // --- 天候・環境設定 UI ---
    if (ImGui::CollapsingHeader("天候プリセット")) {
        auto &wpMgr = WeatherPresetManager::GetInstance();
        const auto &presets = wpMgr.GetPresets();

        // プリセットが存在しない場合のメッセージ表示
        if (presets.empty()) {
            ImGui::Text("プリセットがありません。");
        } else {
            // 現在のプリセット名を取得
            std::string currentPresetName = stageMap.GetWeatherPresetName();
            if (currentPresetName.empty()) {
                currentPresetName = presets[0].name;
                stageMap.SetWeatherPresetName(currentPresetName);
            }

            // ドロップダウン
            if (ImGui::BeginCombo("プリセット", currentPresetName.c_str())) {
                for (const auto &p : presets) {
                    bool isSelected = (currentPresetName == p.name);
                    if (ImGui::Selectable(p.name.c_str(), isSelected)) {
                        stageMap.SetWeatherPresetName(p.name);
                        // 選んだ瞬間にパラメータをステージに反映
                        stageMap.SetClearColor(p.clearColor);
                        stageMap.SetLightIntensity(p.lightIntensity);
                        stageMap.SetLightColor(p.lightColor);
                        stageMap.SetLightDirection(p.lightDirection);
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            // 現在のプリセットを編集する
            const WeatherPreset *storedPreset = wpMgr.GetPresetByName(currentPresetName);
            WeatherPreset editedPreset = storedPreset ? *storedPreset : WeatherPreset{};
            WeatherPreset *currentPreset = storedPreset ? &editedPreset : nullptr;
            if (currentPreset) {
                ImGui::Separator();
                ImGui::Text("光の設定");
                ImGui::ColorEdit3("光の色", &currentPreset->lightColor.x);
                ImGui::SliderFloat("光の強さ", &currentPreset->lightIntensity, 0.0f, 5.0f);
                ImGui::SliderFloat3("光の方向", &currentPreset->lightDirection.x, -1.0f, 1.0f);
                ImGui::ColorEdit4("背景の色", &currentPreset->clearColor.x);

                ImGui::Separator();
                ImGui::Text("空の設定");
                ImGui::ColorEdit4("空の色", &currentPreset->skyColor.x);
                ImGui::SliderFloat("空の明るさ", &currentPreset->skyBrightness, 0.0f, 2.0f);
                ImGui::Checkbox("プレイ中に昼夜を変える", &currentPreset->dayNightEnabled);

                ImGui::Separator();
                ImGui::Text("雲の設定");
                ImGui::Checkbox("雲を表示する", &currentPreset->cloudEnabled);
                if (currentPreset->cloudEnabled) {
                    ImGui::ColorEdit4("雲の色", &currentPreset->cloudColor.x);
                    ImGui::SliderFloat("雲の量", &currentPreset->cloudDensity, 0.02f, 2.0f);
                    ImGui::SliderFloat("雲の大きさ", &currentPreset->cloudSize, 0.2f, 4.0f);
                    ImGui::SliderFloat("雲の高さ", &currentPreset->cloudAltitudeOffset, 2.0f, 30.0f);
                }

                ImGui::Separator();
                ImGui::Text("天候の粒子");
                ImGui::Checkbox("粒子を表示する", &currentPreset->particleEnabled);
                if (currentPreset->particleEnabled) {
                    // Texture is a string, we might just provide a predefined list or text input for now
                    // ImGui::InputText("Texture", &currentPreset->particleTexture...); (skipped for simplicity, just use white.png)
                    ImGui::SliderFloat("一秒に出す数", &currentPreset->emitRate, 0.0f, 1000.0f);
                    ImGui::SliderFloat3("発生する範囲", &currentPreset->emitSize.x, 0.1f, 100.0f);
                    ImGui::SliderFloat3("動く方向と速さ", &currentPreset->velocity.x, -20.0f, 20.0f);
                    ImGui::SliderFloat3("速さのばらつき", &currentPreset->velocityRandom.x, 0.0f, 10.0f);
                    ImGui::SliderFloat3("粒の大きさ", &currentPreset->particleSize.x, 0.01f, 2.0f);
                    ImGui::SliderFloat("消えるまでの秒数", &currentPreset->particleLife, 0.1f, 10.0f);
                    ImGui::ColorEdit4("粒子の色", &currentPreset->particleColor.x);
                    const char *impactNames[] = {"None", "Rain", "Snow"};
                    int impactIndex = currentPreset->impactEffect == "Rain"   ? 1
                                      : currentPreset->impactEffect == "Snow" ? 2
                                                                              : 0;
                    if (ImGui::Combo("Ground Impact", &impactIndex, impactNames, IM_ARRAYSIZE(impactNames))) {
                        currentPreset->impactEffect = impactNames[impactIndex];
                    }
                }

                if (!currentPreset->stormPreset.empty()) {
                    ImGui::Text("Storm Effect: %s", currentPreset->stormPreset.c_str());
                    ImGui::TextDisabled("詳細はエフェクト画面のプリセットで調整できます。");
                }

                if (ImGui::Button("このプリセットを更新")) {
                    wpMgr.UpdatePreset(*currentPreset);
                    wpMgr.SavePresets();
                }
                ImGui::SameLine();
                if (ImGui::Button("新しいプリセットとして保存")) {
                    WeatherPreset newPreset = *currentPreset;
                    newPreset.name = currentPreset->name + " (Copy)";
                    wpMgr.AddPreset(newPreset);
                    wpMgr.SavePresets();
                    stageMap.SetWeatherPresetName(newPreset.name);
                }

                // 編集中の内容をリアルタイムでステージに反映する
                stageMap.SetClearColor(currentPreset->clearColor);
                stageMap.SetLightIntensity(currentPreset->lightIntensity);
                stageMap.SetLightColor(currentPreset->lightColor);
                stageMap.SetLightDirection(currentPreset->lightDirection);
                wpMgr.UpdatePreset(*currentPreset);
            }
        }
    }

    // --- 環境・ライティング設定 UI ---
    if (ImGui::CollapsingHeader("空と光の調整", ImGuiTreeNodeFlags_DefaultOpen)) {
        Engine::Vector4 clearColor = stageMap.GetClearColor();
        if (ImGui::ColorEdit4("空・背景の色", &clearColor.x)) {
            stageMap.SetClearColor(clearColor);
        }

        Engine::Vector3 lightColor = stageMap.GetLightColor();
        if (ImGui::ColorEdit3("光の色", &lightColor.x)) {
            stageMap.SetLightColor(lightColor);
        }

        float lightIntensity = stageMap.GetLightIntensity();
        if (ImGui::SliderFloat("光の強さ", &lightIntensity, 0.0f, 3.0f)) {
            stageMap.SetLightIntensity(lightIntensity);
        }

        Engine::Vector3 lightDir = stageMap.GetLightDirection();
        bool dirChanged = false;
        dirChanged |= ImGui::SliderFloat("光の向き X", &lightDir.x, -1.0f, 1.0f);
        dirChanged |= ImGui::SliderFloat("光の向き Y", &lightDir.y, -1.0f, 1.0f);
        dirChanged |= ImGui::SliderFloat("光の向き Z", &lightDir.z, -1.0f, 1.0f);
        if (dirChanged) {
            stageMap.SetLightDirection(lightDir);
        }
    }

    if (ImGui::CollapsingHeader("描画の詳細設定")) {
        // ブロック全体の均等スケール調整用スライダー
        if (ImGui::SliderFloat("全ブロックの大きさ", &editorUniformBlockScale_, 0.1f, 3.0f)) {
            editorBlockScale_ = {editorUniformBlockScale_, editorUniformBlockScale_, editorUniformBlockScale_};
            if (stageRenderer) {
                stageRenderer->SetBlockScale(editorBlockScale_);
                stageRenderer->BuildFromStageMap(stageMap);
            }
        }
    }

#endif
}

// シャボン玉に入れる立体パーツを作成する。
void StageEditorController::DrawPartsPanel(StageMap &stageMap, StageRenderer *stageRenderer) {
#ifdef USE_IMGUI
    // --- 自分でブロックパーツを作成・カスタマイズする UI ---
    if (ImGui::CollapsingHeader("シャボン玉に入れる立体パーツ", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("作るパーツを選ぶ");
        for (int i = 1; i <= 5; ++i) {
            char label[16];
            sprintf_s(label, "Part %d", i);
            // 5つのカスタムパーツスロットを横並びで表示
            if (i > 1) {
                ImGui::SameLine();
            }

            bool isCurrent = (selectedCustomPartSlot_ == i);
            // 選択中のスロットは色を変えて強調表示
            if (isCurrent) {
                ImGui::PushStyleColor(ImGuiCol_Button, (ImVec4)ImColor::HSV(0.6f, 0.6f, 0.6f));
            }
            // スロットボタンを描画し、クリックされたら選択中のスロットを更新
            if (ImGui::Button(label)) {
                selectedCustomPartSlot_ = i;
            }
            // 選択中のスロットの色を元に戻す
            if (isCurrent) {
                ImGui::PopStyleColor();
            }
        }

        const auto *originalPart = stageMap.GetCustomPart(selectedCustomPartSlot_);
        // 選択中のカスタムパーツが存在する場合、編集UIを表示
        if (originalPart) {
            auto editedPart = *originalPart;
            auto *part = &editedPart;
            bool changed = false;

            // 1. パーツ名編集
            char nameBuf[32];
            strcpy_s(nameBuf, part->name.c_str());
            if (ImGui::InputText("パーツの名前", nameBuf, sizeof(nameBuf))) {
                part->name = nameBuf;
                changed = true;
            }

            // 2. カラー編集
            float color[3] = {part->colorR, part->colorG, part->colorB};
            if (ImGui::ColorEdit3("パーツの色", color)) {
                part->colorR = color[0];
                part->colorG = color[1];
                part->colorB = color[2];
                changed = true;
            }

            ImGui::Separator();
            ImGui::Text("3 × 3 × 3 マスで形を作る");
            ImGui::Text("マスを押すと 空 → 石 → はしご の順に変わります。");

            // 編集対象のY座標（レイヤー 0〜2）
            static int editY = 0;
            ImGui::Text("編集する高さ：");
            for (int ly = 0; ly < StageGrid::kCustomPartSize; ++ly) {
                char layerLabel[16];
                sprintf_s(layerLabel, "Y = %d", ly);
                if (ly > 0) {
                    ImGui::SameLine();
                }
                if (ImGui::RadioButton(layerLabel, &editY, ly)) {
                    // レイヤー変更
                }
            }

            // 3x3 グリッドの描画 (z, x)
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
            for (int lz = 2; lz >= 0; --lz) { // 奥から手前へ
                for (int lx = 0; lx < StageGrid::kCustomPartSize; ++lx) {
                    if (lx > 0) {
                        ImGui::SameLine();
                    }

                    auto &cell = part->cells[editY][lz][lx];
                    char btnLabel[64];

                    // スロット番号とセル座標で一意なIDを作る
                    sprintf_s(btnLabel, "%s##%d_%d_%d_%d",
                              (cell.type == BlockType::Wall)     ? "WALL"
                              : (cell.type == BlockType::Ladder) ? "LAD"
                                                                 : " . ",
                              selectedCustomPartSlot_, editY, lz, lx);

                    // セル別のカラーをボタンカラーに反映
                    if (cell.type != BlockType::None) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(part->colorR, part->colorG, part->colorB, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(part->colorR * 1.1f, part->colorG * 1.1f,
                                                                             part->colorB * 1.1f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(part->colorR * 0.8f, part->colorG * 0.8f,
                                                                            part->colorB * 0.8f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.15f, 0.15f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.3f, 0.3f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
                    }

                    // セルボタンを描画し、クリックされたらセルの種類をトグル切り替え
                    if (ImGui::Button(btnLabel, ImVec2(55.0f, 40.0f))) {
                        // トグル切り替え: None -> Wall -> Ladder -> None
                        if (cell.type == BlockType::None) {
                            cell.type = BlockType::Wall;
                        } else if (cell.type == BlockType::Wall) {
                            cell.type = BlockType::Ladder;
                        } else {
                            cell.type = BlockType::None;
                        }
                        changed = true;
                    }
                    ImGui::PopStyleColor(3);
                }
            }
            ImGui::PopStyleVar();

            // 一括クリアボタン
            if (ImGui::Button("このパーツの全マスを空にする")) {
                for (int y = 0; y < StageGrid::kCustomPartSize; ++y) {
                    for (int z = 0; z < StageGrid::kCustomPartSize; ++z) {
                        for (int x = 0; x < StageGrid::kCustomPartSize; ++x) {
                            part->cells[y][z][x].type = BlockType::None;
                        }
                    }
                }
                changed = true;
            }

            // 変更があったら3D表示をリアルタイム再構築！
            if (changed && stageMap.SetCustomPart(selectedCustomPartSlot_, editedPart) && stageRenderer) {
                stageRenderer->BuildFromStageMap(stageMap);
            }
        }
    }

#endif
}

// 選択したブロックに固有の設定だけを表示する。
void StageEditorController::DrawBlockSettings(StageMap &stageMap) {
#ifdef USE_IMGUI
    // --- ブロックタイプ別の追加設定 UI ---
    if (selectedBlockType_ == BlockType::Key) {
        ImGui::Checkbox("触れると拾える、ゴールを開ける鍵", &collectibleKey_);
        ImGui::TextWrapped("チェックを外すとFで拾う扉用の鍵になります。シャボン玉には配置用の道具を入れます。");
    }
    if (selectedBlockType_ == BlockType::BubblePickup) {
        // バブルの中身を選択するUI
        if (ImGui::CollapsingHeader("シャボン玉の中身", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("入れる道具・パーツ：");

            int currentItem = 0;
            // bubbleInsideCustomSlot_ が 1〜5 の場合はカスタムパーツ、0 はデフォルトブロック
            if (bubbleInsideCustomSlot_ >= 1 && bubbleInsideCustomSlot_ <= 5) {
                currentItem = bubbleInsideCustomSlot_ + 1;
            } else {
                // デフォルトブロックの選択肢を反映
                currentItem = (bubbleInsideBlockType_ == BlockType::Ladder) ? 1 : 0;
            }

            // コンボボックスの選択肢を作成
            std::vector<std::string> comboItems = {"石ブロック", "はしご"};
            for (int i = 1; i <= 5; ++i) {
                // カスタムパーツの名前を取得して表示名に反映
                const auto *part = stageMap.GetCustomPart(i);
                std::string displayName = "作ったパーツ " + std::to_string(i);
                // カスタムパーツの名前が空でなければ、表示名に追加
                if (part && !part->name.empty()) {
                    displayName += " (" + part->name + ")";
                }
                comboItems.push_back(displayName);
            }

            std::vector<const char *> itemsPtr;
            // const char* の配列に変換して ImGui::Combo に渡す
            for (const auto &item : comboItems) {
                itemsPtr.push_back(item.c_str());
            }

            // コンボボックスを描画し、選択が変更された場合の処理
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::Combo("##中に入れる物", &currentItem, itemsPtr.data(), static_cast<int>(itemsPtr.size()))) {
                static constexpr std::array<BlockType, 2> kStandard{{BlockType::Wall, BlockType::Ladder}};
                if (currentItem >= 0 && currentItem < static_cast<int>(kStandard.size())) {
                    bubbleInsideBlockType_ = kStandard[currentItem];
                    bubbleInsideCustomSlot_ = 0;
                } else {
                    // カスタムパーツの選択肢を反映
                    bubbleInsideCustomSlot_ = currentItem - 1; // 1〜5
                    const auto *part = stageMap.GetCustomPart(bubbleInsideCustomSlot_);
                    if (part) {
                        bubbleInsideBlockType_ = part->baseType;
                    }
                }
            }
        }
    }

    // ドアの設定 UI
    if (selectedBlockType_ == BlockType::Door) {
        // ドアの設定を表示する折りたたみヘッダー
        if (ImGui::CollapsingHeader("ワープ扉の設定", ImGuiTreeNodeFlags_DefaultOpen)) {
            // ドアの番号を 1 〜 9 の間で選べるスライダー（または InputInt）
            ImGui::SliderInt("つながる扉の番号", &selectedDoorId_, 1, 9, "ID: %d");
            ImGui::Text("同じ番号の扉を2つ置くとつながります。");
        }
    }

    if (selectedBlockType_ == BlockType::PSwitch || selectedBlockType_ == BlockType::PBlock ||
        selectedBlockType_ == BlockType::PBlockAppears) {
        // PスイッチとPブロックの設定を表示する折りたたみヘッダー
        if (ImGui::CollapsingHeader("Pスイッチの設定", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderInt("連動する番号", &selectedPSwitchId_, 1, 9, "ID: %d");
            ImGui::Text("同じ番号のスイッチとブロックが連動します。");
        }
    }

    if (selectedBlockType_ == BlockType::TimedBlock) {
        if (ImGui::CollapsingHeader("時間差の足場の設定", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SliderInt("グループ番号", &selectedTimedGroupId_, 1, 9, "Group: %d");
            ImGui::SliderInt("出る順番", &selectedTimedOrderId_, 0, 9, "Order: %d");
            ImGui::Text("同じグループの足場が順番に現れます。");
        }
    }

    // ツールバー描画
#endif
}

// ステージ選択へ表示する順番を編集する。
void StageEditorController::DrawPlaylistPanel(StageMap &stageMap, StageRenderer *stageRenderer, Player *player) {
#ifdef USE_IMGUI
    if (ImGui::CollapsingHeader("ステージ選択に出す順番（詳細）")) {
        ImGui::TextWrapped("ここで保存した順番が、ゲームのステージ選択に使われます。");
        ImGui::Separator();

        ImGui::Columns(2, "PlaylistColumns");
        ImGui::Text("保存されているステージ");
        ImGui::NextColumn();
        ImGui::Text("ゲームに登場する順番");
        ImGui::NextColumn();
        ImGui::Separator();

        ImGui::BeginChild("AvailableStages", ImVec2(0, 150), true);
        for (int i = 0; i < availableFiles_.size(); ++i) {
            if (ImGui::Selectable(availableFiles_[i].c_str(), selectedAvailableIndex_ == i)) {
                selectedAvailableIndex_ = i;
            }
        }
        ImGui::EndChild();

        if (ImGui::Button("順番に追加 →") && selectedAvailableIndex_ >= 0 &&
            selectedAvailableIndex_ < availableFiles_.size()) {
            campaignFiles_.push_back(availableFiles_[selectedAvailableIndex_]);
            availableFiles_.erase(availableFiles_.begin() + selectedAvailableIndex_);
            selectedAvailableIndex_ = -1;
        }
        ImGui::SameLine();
        if (ImGui::Button("開く##Available") && selectedAvailableIndex_ >= 0 &&
            selectedAvailableIndex_ < availableFiles_.size()) {
            std::string fullPath = "Resources/Stages/" + availableFiles_[selectedAvailableIndex_];
            LoadStage(stageMap, stageRenderer, player, fullPath);
        }

        ImGui::NextColumn();

        ImGui::BeginChild("CampaignStages", ImVec2(0, 150), true);
        for (int i = 0; i < campaignFiles_.size(); ++i) {
            std::string label = "Stage " + std::to_string(i + 1) + ": " + campaignFiles_[i];
            if (ImGui::Selectable(label.c_str(), selectedCampaignIndex_ == i)) {
                selectedCampaignIndex_ = i;
            }
        }
        ImGui::EndChild();

        if (ImGui::Button("← 順番から外す") && selectedCampaignIndex_ >= 0 &&
            selectedCampaignIndex_ < campaignFiles_.size()) {
            availableFiles_.push_back(campaignFiles_[selectedCampaignIndex_]);
            campaignFiles_.erase(campaignFiles_.begin() + selectedCampaignIndex_);
            selectedCampaignIndex_ = -1;
        }

        ImGui::SameLine();
        if (ImGui::Button("開く##Campaign") && selectedCampaignIndex_ >= 0 &&
            selectedCampaignIndex_ < campaignFiles_.size()) {
            std::string fullPath = "Resources/Stages/" + campaignFiles_[selectedCampaignIndex_];
            LoadStage(stageMap, stageRenderer, player, fullPath);
        }

        ImGui::SameLine();
        if (ImGui::Button("上へ") && selectedCampaignIndex_ > 0 && selectedCampaignIndex_ < campaignFiles_.size()) {
            std::swap(campaignFiles_[selectedCampaignIndex_], campaignFiles_[selectedCampaignIndex_ - 1]);
            selectedCampaignIndex_--;
        }

        ImGui::SameLine();
        if (ImGui::Button("下へ") && selectedCampaignIndex_ >= 0 &&
            selectedCampaignIndex_ < campaignFiles_.size() - 1) {
            std::swap(campaignFiles_[selectedCampaignIndex_], campaignFiles_[selectedCampaignIndex_ + 1]);
            selectedCampaignIndex_++;
        }

        ImGui::Columns(1);
        ImGui::Separator();

        if (ImGui::Button("この順番を保存")) {
            SaveCampaignSequence();
        }
        ImGui::SameLine();
        if (ImGui::Button("保存済みの順番に戻す")) {
            LoadCampaignSequence();
        }
    }

#endif
}

// ImGui 内にブロック一覧ボタンや回転・配置・削除ボタンなどのツールバーを描画します。
void StageEditorController::DrawEditorToolbar(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor,
                                              Player *player) {
#ifdef USE_IMGUI
    if (!mapCursor) {
        return;
    }
    ImGui::TextColored({.55f, .83f, 1, 1}, "1 置くものを選ぶ");
    ImGui::BeginChild("SelectedBlockCard", {0, 104}, true);
    ImGui::TextColored({1, .84f, .40f, 1}, "選択中：%s", StageEditorLabels::Name(selectedBlockType_));
    if (bubbleInsideCustomSlot_ > 0) {
        const auto *part = stageMap.GetCustomPart(bubbleInsideCustomSlot_);
        if (part) {
            ImGui::TextWrapped("パーツ：%s", part->name.c_str());
        }
    }
    ImGui::TextWrapped("%s", StageEditorLabels::Hint(selectedBlockType_));
    ImGui::EndChild();
    const float tileWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * .5f;
    struct Category {
        const char *name;
        std::vector<BlockType> types;
    };
    const Category categories[]{
        {"地形",
         {BlockType::Ground, BlockType::Wall, BlockType::Ladder, BlockType::CrumblingFloor, BlockType::IceBlock,
          BlockType::MovingFloor, BlockType::TransparentBlock}},
        {"仕掛け",
         {BlockType::Goal, BlockType::Key, BlockType::BubblePickup, BlockType::Door, BlockType::PSwitch,
          BlockType::PBlock, BlockType::PBlockAppears, BlockType::OnOffSwitch, BlockType::OnBlock, BlockType::OffBlock,
          BlockType::KeyBlock, BlockType::TimedBlock}},
        {"敵", {BlockType::Spike, BlockType::EnemyWalker, BlockType::EnemyFlyer, BlockType::EnemyChaser}},
        {"開始", {BlockType::PlayerStart, BlockType::Checkpoint, BlockType::Star}}};
    if (ImGui::BeginTabBar("BlockCategoryTabs")) {
        for (const auto &category : categories) {
            if (ImGui::BeginTabItem(category.name)) {
                for (size_t index = 0; index < category.types.size(); ++index) {
                    const auto type = category.types[index];
                    const bool selected = selectedBlockType_ == type && bubbleInsideCustomSlot_ == 0;
                    if (selected) {
                        ImGui::PushStyleColor(ImGuiCol_Button, {.16f, .43f, .60f, 1});
                    }
                    if (ImGui::Button(StageEditorLabels::Name(type), {tileWidth, 40})) {
                        selectedBlockType_ = type;
                        bubbleInsideCustomSlot_ = 0;
                    }
                    if (selected) {
                        ImGui::PopStyleColor();
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s", StageEditorLabels::Hint(type));
                    }
                    if (index % 2 == 0 && index + 1 < category.types.size()) {
                        ImGui::SameLine();
                    }
                }
                ImGui::EndTabItem();
            }
        }
        if (ImGui::BeginTabItem("パーツ")) {
            ImGui::TextWrapped("右の「パーツ」で形を作ると、ここから置けます。");
            for (int slot = 1; slot <= StageGrid::kCustomPartCount; ++slot) {
                const auto *part = stageMap.GetCustomPart(slot);
                if (!part) {
                    continue;
                }
                ImGui::PushID(slot);
                const auto label = part->name.empty() ? std::string("パーツ ") + std::to_string(slot) : part->name;
                if (ImGui::Button(label.c_str(), {-FLT_MIN, 36})) {
                    selectedBlockType_ = part->baseType;
                    bubbleInsideCustomSlot_ = slot;
                }
                ImGui::PopID();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if ((selectedBlockType_ == BlockType::Ground || selectedBlockType_ == BlockType::Wall) &&
        bubbleInsideCustomSlot_ == 0) {
        const char *names[]{"基本の素材", "苔むした石", "砂岩",         "敷石",  "木材",
                            "赤レンガ",   "青灰色の石", "青緑のタイル", "大理石"};
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::Combo("##TerrainMaterial", &terrainMaterialSelection_, names, IM_ARRAYSIZE(names));
        ImGui::TextDisabled("↑ 地面・壁の素材");
    }
    if (selectedBlockType_ == BlockType::MovingFloor) {
        ImGui::Text("足場の移動先（今の場所から何マス）");
        ImGui::SliderInt("横 X", &currentMoveOffset_.x, -10, 10);
        ImGui::SliderInt("高さ Y", &currentMoveOffset_.y, -10, 10);
        ImGui::SliderInt("奥行 Z", &currentMoveOffset_.z, -10, 10);
    }
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored({.55f, .83f, 1, 1}, "2 カーソルの場所へ置く");
    ImGui::PushStyleColor(ImGuiCol_Button, {.12f, .40f, .53f, 1});
    if (ImGui::Button("置く  [ Enter / Space ]", {-FLT_MIN, 42})) {
        ApplyPlacement(stageMap, stageRenderer, mapCursor, player);
    }
    ImGui::PopStyleColor();
    const auto cursor = mapCursor->GetIndex();
    const auto *cell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);
    const bool empty = !cell || cell->type == BlockType::None;
    ImGui::TextWrapped("この場所：%s", empty ? "まだ何もありません" : StageEditorLabels::Name(cell->type));
    ImGui::BeginDisabled(empty);
    if (ImGui::Button("向きを変える  [ R ]", {-FLT_MIN, 32})) {
        stageMap.EditCell(cursor, [](MapCell &value) { value.rotationY += 1.5708f; });
        if (stageRenderer) {
            stageRenderer->BuildFromStageMap(stageMap);
        }
    }
    ImGui::PushStyleColor(ImGuiCol_Button, {.48f, .22f, .22f, 1});
    if (ImGui::Button("消す  [ Delete ]", {-FLT_MIN, 32})) {
        stageMap.RemoveBlock(cursor);
        if (stageRenderer) {
            stageRenderer->BuildFromStageMap(stageMap);
        }
    }
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    ImGui::Spacing();
#endif
}

// 現在のカーソル位置に対して、選択中のブロック（またはドアのペアリング）を配置・適用します。
void StageEditorController::ApplyPlacement(StageMap &stageMap, StageRenderer *stageRenderer, MapCursor *mapCursor,
                                           Player *player) {
    if (!mapCursor) {
        return;
    }

    const Int3 &cursor = mapCursor->GetIndex();
    const MapCell *oldCell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);

    // ==========================================================
    // ドア配置時の特殊処理（ペアリング管理）
    // ==========================================================
    if (selectedBlockType_ == BlockType::Door) {
        // 第3引数の variant に選択中のドア番号 (selectedDoorId_) を渡して配置
        stageMap.SetBlock(cursor, BlockType::Door, selectedDoorId_);

        // 既存のファイル保存フォーマット（直後に座標を3つ要求する仕様）との互換性を保つため、
        // doorTargetIndex には一旦自身の座標かダミー値を書き込んでおきます
        const MapCell *cell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);
        if (cell) {
            stageMap.EditCell(cursor, [&](MapCell &value) { value.doorTargetIndex = cursor; });
        }
    } // ==========================================================
    // ▼ 追加：Pスイッチ / Pブロック配置時の特殊処理
    // ==========================================================
    else if (selectedBlockType_ == BlockType::PSwitch || selectedBlockType_ == BlockType::PBlock ||
             selectedBlockType_ == BlockType::PBlockAppears) {
        stageMap.SetBlock(cursor, selectedBlockType_, selectedPSwitchId_);

        const MapCell *cell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);
        // Pブロックの場合は、最初はすり抜ける状態にするかどうかを設定
        if (cell && selectedBlockType_ == BlockType::PBlock) {
            stageMap.EditCell(cursor, [](MapCell &value) {
                value.isSolid = true;
                value.isHidden = false;
            });
        } else if (cell && selectedBlockType_ == BlockType::PBlockAppears) {
            stageMap.EditCell(cursor, [](MapCell &value) {
                value.isSolid = false;
                value.isHidden = false;
            });
        }
    } else if (selectedBlockType_ == BlockType::TimedBlock) {
        int variant = selectedTimedGroupId_ * 10 + selectedTimedOrderId_;
        stageMap.SetBlock(cursor, selectedBlockType_, variant);
    } else {
        // 通常のブロック配置
        int variant = selectedBlockType_ == BlockType::Key && collectibleKey_ ? 1 : 0;
        if ((selectedBlockType_ == BlockType::Ground || selectedBlockType_ == BlockType::Wall) &&
            bubbleInsideCustomSlot_ == 0 && terrainMaterialSelection_ > 0) {
            variant = TerrainMaterials::kFirstVariant + terrainMaterialSelection_ - 1;
        }
        if (selectedBlockType_ == BlockType::BubblePickup) {
            // シャボン玉の場合：中身のベースタイプとカスタムIDをパックして variant に仕込む
            variant = PackBubbleContents(bubbleInsideBlockType_, bubbleInsideCustomSlot_);
            stageMap.SetBlock(cursor, selectedBlockType_, variant);
        } else if (selectedBlockType_ == BlockType::Wall || selectedBlockType_ == BlockType::Ladder) {
            // カスタムブロックを直接配置する場合：variant にカスタムIDをそのまま仕込む
            if (bubbleInsideCustomSlot_ >= 1 && bubbleInsideCustomSlot_ <= 5) {
                variant = bubbleInsideCustomSlot_;

                // 🌟 複合カスタムアセンブリパーツを一括配置！！！
                const auto *part = stageMap.GetCustomPart(bubbleInsideCustomSlot_);
                if (part && !part->IsEmpty()) {
                    // アセンブリの各セルを一括配置
                    for (int ly = 0; ly < StageGrid::kCustomPartSize; ++ly) {
                        for (int lz = 0; lz < StageGrid::kCustomPartSize; ++lz) {
                            for (int lx = 0; lx < StageGrid::kCustomPartSize; ++lx) {
                                const auto &cell = part->cells[ly][lz][lx];
                                if (cell.type == BlockType::None) {
                                    continue; // 空セルは無視
                                }

                                Int3 targetPos = {cursor.x + lx, cursor.y + ly, cursor.z + lz};
                                if (stageMap.IsInside(targetPos)) {
                                    stageMap.SetBlock(targetPos, cell.type, bubbleInsideCustomSlot_);
                                }
                            }
                        }
                    }
                } else {
                    // 空なら1マスだけフォールバック配置
                    stageMap.SetBlock(cursor, selectedBlockType_, variant);
                }
            } else {
                // 通常の1マス配置
                stageMap.SetBlock(cursor, selectedBlockType_, variant);
            }
        } else {
            // その他の通常ブロック配置
            stageMap.SetBlock(cursor, selectedBlockType_, variant);
        }

        // プレイヤースタート地点の場合は即座にプレイヤー座標も更新する
        const MapCell *cell = stageMap.GetCell(cursor.x, cursor.y, cursor.z);
        if (cell && selectedBlockType_ == BlockType::MovingFloor) {
            stageMap.EditCell(cursor, [&](MapCell &value) { value.moveOffset = currentMoveOffset_; });
        }
        // プレイヤースタート地点の場合は即座にプレイヤー座標も更新する
        if (selectedBlockType_ == BlockType::PlayerStart && player) {
            Engine::Vector3 startPos = {static_cast<float>(cursor.x), static_cast<float>(cursor.y) + 1.1f,
                                        static_cast<float>(cursor.z)};

            player->SetPosition(startPos);
            player->SetRespawnPosition(startPos);
        }
    }

    // 見た目の再構築
    if (stageRenderer) {
        stageRenderer->BuildFromStageMap(stageMap);
    }
}

// キーの押下状態を判定し、押しっぱなし時の連続入力をサポートする関数
bool StageEditorController::RepeatKey(Engine::Input *input, BYTE key, int firstDelay, int interval) {
    if (input->TriggerKey(key)) {
        return true; // 押した瞬間
    }

    if (!input->PushKey(key)) {
        return false;
    }

    // 押しっぱなし中の連続入力
    if (holdFrame_ >= firstDelay && ((holdFrame_ - firstDelay) % interval == 0)) {
        return true;
    }

    return false;
}

// sequence.txt を読み込み、campaignFiles_ と availableFiles_ を更新する
void StageEditorController::LoadCampaignSequence() {
    campaignFiles_.clear();
    availableFiles_.clear();
    std::string sequencePath = "Resources/Stages/sequence.txt";
    std::string stageDir = "Resources/Stages/";

    // sequence.txt が存在する場合、各行を読み込んで campaignFiles_ に追加
    if (std::filesystem::exists(sequencePath)) {
        std::ifstream ifs(sequencePath);
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty()) {
                campaignFiles_.push_back(line);
            }
        }
    }

    // ステージディレクトリ内の .txt ファイルをスキャンして、sequence.txt に含まれていないものを availableFiles_ に追加
    if (std::filesystem::exists(stageDir)) {
        for (const auto &entry : std::filesystem::directory_iterator(stageDir)) {
            if (entry.is_regular_file()) {
                std::string fileName = entry.path().filename().string();
                if (fileName.ends_with(".txt") && fileName != "sequence.txt") {
                    // Check if not in campaign
                    if (std::find(campaignFiles_.begin(), campaignFiles_.end(), fileName) == campaignFiles_.end()) {
                        availableFiles_.push_back(fileName);
                    }
                }
            }
        }
    }
}

// sequence.txt に現在の campaignFiles_ の内容を書き込む
void StageEditorController::SaveCampaignSequence() {
    std::string sequencePath = "Resources/Stages/sequence.txt";
    std::ofstream ofs(sequencePath);
    for (const auto &fileName : campaignFiles_) {
        ofs << fileName << "\n";
    }
}
