#include "SkinningEditorController.h"
#include "Player.h"
#include "Object3dCommon.h"
#include "DirectXCommon.h"
#include "TextureManager.h"
#include "ParticleManager.h"
#include "externals/imgui/imgui.h"
#include "json.hpp"

#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio> // sprintf_s
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>

#include "EditorAssetPaths.h"

using EditorAssetPaths::GetDisplayFileName;
using EditorAssetPaths::SplitModelPath;

namespace {
using Json = nlohmann::json;
// 拡張子などから、モデル資産の種類を判定する。
const char *GetModelAssetKind(int index, int objStartIndex, int gltfStartIndex) {
    if (index == 0) {
        return "SKIN";
    }
    if (index >= objStartIndex && index < gltfStartIndex) {
        return "OBJ";
    }
    return "GLTF";
}
// モデル資産の種類を、一覧表示に使う名前へ変換する。
const char *GetModelAssetDisplayKind(int index, int objStartIndex, int gltfStartIndex, bool hasThumbnail) {
    if (index >= objStartIndex && index < gltfStartIndex && hasThumbnail) {
        return "OBJ+IMG";
    }
    if (index >= gltfStartIndex && hasThumbnail) {
        return "GLTF+IMG";
    }

    return GetModelAssetKind(index, objStartIndex, gltfStartIndex);
}
// モデル資産の種類に対応した、一覧表示用の色を返す。
ImVec4 GetModelAssetColor(int index, int objStartIndex, int gltfStartIndex) {
    if (index == 0) {
        return ImVec4(0.32f, 0.50f, 0.76f, 1.0f);
    }
    if (index >= objStartIndex && index < gltfStartIndex) {
        return ImVec4(0.42f, 0.63f, 0.78f, 1.0f);
    }
    return ImVec4(0.35f, 0.62f, 0.52f, 1.0f);
}
/// <summary>OBJ頂点からモデル空間の中心と全体サイズを求める。</summary>
bool ReadObjLocalBounds(const std::string &filePath, Engine::Vector3 &outCenter, Engine::Vector3 &outSize) {
    std::ifstream file(filePath);
    if (!file.is_open()) {
        return false;
    }

    const float highest = (std::numeric_limits<float>::max)();
    Engine::Vector3 minimum{highest, highest, highest};
    Engine::Vector3 maximum{-highest, -highest, -highest};
    bool foundVertex = false;
    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("v ", 0) != 0) {
            continue;
        }
        std::istringstream stream(line.substr(2));
        Engine::Vector3 vertex{};
        if (!(stream >> vertex.x >> vertex.y >> vertex.z)) {
            continue;
        }
        minimum.x = (std::min)(minimum.x, vertex.x);
        minimum.y = (std::min)(minimum.y, vertex.y);
        minimum.z = (std::min)(minimum.z, vertex.z);
        maximum.x = (std::max)(maximum.x, vertex.x);
        maximum.y = (std::max)(maximum.y, vertex.y);
        maximum.z = (std::max)(maximum.z, vertex.z);
        foundVertex = true;
    }
    if (!foundVertex) {
        return false;
    }

    outCenter = {(minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f, (minimum.z + maximum.z) * 0.5f};
    outSize = {maximum.x - minimum.x, maximum.y - minimum.y, maximum.z - minimum.z};
    return true;
}
// サムネイル・種類・名前をまとめ、モデル選択用のタイルを描く。
bool DrawTexturedModelTile(ImTextureID textureId, const ImVec2 &size, bool selected, const char *kind) {
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("textured_model_tile", size);
    ImDrawList *drawList = ImGui::GetWindowDrawList();

    const ImU32 bgColor = selected ? IM_COL32(214, 156, 58, 255) : IM_COL32(58, 65, 76, 255);
    const ImU32 sideColor = IM_COL32(44, 50, 60, 255);
    const ImU32 lineColor = IM_COL32(218, 226, 238, 230);
    const ImU32 labelBg = IM_COL32(21, 25, 31, 210);
    const ImU32 labelText = IM_COL32(245, 248, 252, 255);

    const ImVec2 end = ImVec2(start.x + size.x, start.y + size.y);
    drawList->AddRectFilled(start, end, bgColor, 4.0f);

    const float frontW = size.x * 0.58f;
    const float frontH = size.y * 0.46f;
    const float depth = size.x * 0.16f;
    const float cx = start.x + size.x * 0.47f;
    const float cy = start.y + size.y * 0.50f;

    ImVec2 f0 = ImVec2(cx - frontW * 0.5f, cy - frontH * 0.5f);
    ImVec2 f1 = ImVec2(cx + frontW * 0.5f, cy - frontH * 0.5f);
    ImVec2 f2 = ImVec2(cx + frontW * 0.5f, cy + frontH * 0.5f);
    ImVec2 f3 = ImVec2(cx - frontW * 0.5f, cy + frontH * 0.5f);
    ImVec2 b0 = ImVec2(f0.x + depth, f0.y - depth * 0.55f);
    ImVec2 b1 = ImVec2(f1.x + depth, f1.y - depth * 0.55f);
    ImVec2 b2 = ImVec2(f2.x + depth, f2.y - depth * 0.55f);

    drawList->AddQuadFilled(b0, b1, f1, f0, IM_COL32(75, 84, 96, 255));
    drawList->AddQuadFilled(f1, b1, b2, f2, sideColor);
    drawList->AddImageQuad(textureId, f0, f1, f2, f3);
    drawList->AddQuad(f0, f1, f2, f3, lineColor, 1.5f);
    drawList->AddLine(f0, b0, lineColor, 1.2f);
    drawList->AddLine(f1, b1, lineColor, 1.2f);
    drawList->AddLine(f2, b2, lineColor, 1.2f);
    drawList->AddLine(b0, b1, lineColor, 1.2f);
    drawList->AddLine(b1, b2, lineColor, 1.2f);

    ImVec2 labelMin = ImVec2(start.x + 5.0f, start.y + 5.0f);
    ImVec2 labelMax = ImVec2(start.x + size.x - 5.0f, labelMin.y + 18.0f);
    drawList->AddRectFilled(labelMin, labelMax, labelBg, 3.0f);
    drawList->AddText(ImVec2(labelMin.x + 5.0f, labelMin.y + 2.0f), labelText, kind);

    return clicked;
}
}

// ==========================================================
//  SkinningEditorController::DrawAssetBrowserPanel
//  Draws model assets scanned from Resources/Models in a Unity-like project panel.
// ==========================================================
void SkinningEditorController::DrawAssetBrowserPanel(Player *player, Engine::Model *defaultObjModel) {
    (void)player;
    (void)defaultObjModel;

    if (modelNames_.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "No model assets found.");
        return;
    }

    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "[ Project Assets ]");
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &assetBrowserGridView_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    ImGui::SliderInt("Tile", &assetTileSize_, 64, 128, "%d px");
    ImGui::SameLine();
    if (ImGui::Button("Rescan Models", ImVec2(120, 22))) {
        const int previousIndex = selectedModelIndex_;
        ScanGltfModels();
        const int maxIndex = static_cast<int>(modelPaths_.size()) - 1;
        ChangePreviewModel(std::clamp(previousIndex, 0, maxIndex));
        assetBrowserStatus_ = "Model assets rescanned.";
    }

    ImGui::Separator();
    ImGui::BeginChild("ModelAssetBrowser", ImVec2(0, 0), false);

    if (assetBrowserGridView_) {
        const float tileSize = static_cast<float>(assetTileSize_);
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        const int rawColumnCount = static_cast<int>(availableWidth / (tileSize + spacing));
        const int columnCount = rawColumnCount > 1 ? rawColumnCount : 1;
        ImGui::Columns(columnCount, nullptr, false);

        for (int i = 0; i < static_cast<int>(modelNames_.size()); ++i) {
            const bool selected = (i == selectedModelIndex_);
            const ImVec4 baseColor = GetModelAssetColor(i, objStartIndex_, gltfStartIndex_);
            const std::string fileName = GetDisplayFileName(modelPaths_[i], modelNames_[i]);
            if (ImGui::IsRectVisible(ImVec2(tileSize, tileSize - 24.0f))) {
                EnsureAssetThumbnail(i);
            }
            const bool hasThumbnail = i < static_cast<int>(assetHasThumbnail_.size()) &&
                                      i < static_cast<int>(assetThumbnailHandles_.size()) && assetHasThumbnail_[i] &&
                                      textureManager_;
            const char *kind = GetModelAssetDisplayKind(i, objStartIndex_, gltfStartIndex_, hasThumbnail);

            ImGui::PushID(i);
            ImGui::PushStyleColor(ImGuiCol_Button, selected ? ImVec4(0.95f, 0.72f, 0.30f, 1.0f) : baseColor);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                                  ImVec4(baseColor.x + 0.08f, baseColor.y + 0.08f, baseColor.z + 0.08f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                                  ImVec4(baseColor.x * 0.85f, baseColor.y * 0.85f, baseColor.z * 0.85f, 1.0f));

            bool clicked = false;
            if (hasThumbnail) {
                D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = assetThumbnailHandles_[i];
                ImTextureID textureId = reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(gpuHandle.ptr));
                clicked = DrawTexturedModelTile(textureId, ImVec2(tileSize, tileSize - 24.0f), selected, kind);
            } else {
                clicked = ImGui::Button(kind, ImVec2(tileSize, tileSize - 24.0f));
            }

            if (clicked) {
                ChangePreviewModel(i);
                assetBrowserStatus_ = "Preview: " + fileName;
            }
            ImGui::PopStyleColor(3);

            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                ImGui::SetDragDropPayload("MODEL_ASSET_INDEX", &i, sizeof(int));
                ImGui::Text("Model: %s", fileName.c_str());
                ImGui::EndDragDropSource();
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                ChangePreviewModel(i);
                if (PlaceAssetInScene(i)) {
                    assetBrowserStatus_ = "Placed in scene: " + fileName;
                } else {
                    assetBrowserStatus_ = sceneEditorStatus_;
                }
            }

            ImGui::TextWrapped("%s", fileName.c_str());
            ImGui::NextColumn();
            ImGui::PopID();
        }

        ImGui::Columns(1);
    } else {
        for (int i = 0; i < static_cast<int>(modelNames_.size()); ++i) {
            const bool selected = (i == selectedModelIndex_);
            const std::string fileName = GetDisplayFileName(modelPaths_[i], modelNames_[i]);
            const bool hasThumbnail = i < static_cast<int>(assetHasThumbnail_.size()) && assetHasThumbnail_[i];
            const std::string rowText =
                std::string(GetModelAssetDisplayKind(i, objStartIndex_, gltfStartIndex_, hasThumbnail)) + "  " +
                fileName;

            ImGui::PushID(i);
            if (ImGui::Selectable(rowText.c_str(), selected)) {
                ChangePreviewModel(i);
                assetBrowserStatus_ = "Preview: " + fileName;
            }
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                ImGui::SetDragDropPayload("MODEL_ASSET_INDEX", &i, sizeof(int));
                ImGui::Text("Model: %s", fileName.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (PlaceAssetInScene(i)) {
                    assetBrowserStatus_ = "Placed in scene: " + fileName;
                } else {
                    assetBrowserStatus_ = sceneEditorStatus_;
                }
            }
            ImGui::PopID();
        }
    }

    if (!assetBrowserStatus_.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.55f, 1.0f), "%s", assetBrowserStatus_.c_str());
    }

    ImGui::EndChild();
}

// 配置モデルの一覧・選択・変換編集を行うパネルを表示する。
void SkinningEditorController::DrawSceneObjectPanel() {
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Scene Objects ]");

    // Assets ブラウザで選択している OBJ を、そのまま独立した配置物としてシーンに追加する。
    // プレイヤー差し替えとは別機能なので、ここでは Player には触らない。
    if (ImGui::Button("Place Selected Asset", ImVec2(-FLT_MIN, 24.0f))) {
        PlaceSelectedAssetInScene();
    }

    // Save/Load は固定パスにせず、授業提出用や検証用に複数ファイルを作れるよう入力欄にしている。
    ImGui::InputText("Scene File", sceneFilePath_, IM_ARRAYSIZE(sceneFilePath_));
    const float halfWidth = ImGui::GetContentRegionAvail().x * 0.5f;
    if (ImGui::Button("Save Scene", ImVec2(halfWidth, 24.0f))) {
        SaveSceneObjects(sceneFilePath_);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Scene", ImVec2(-FLT_MIN, 24.0f))) {
        LoadSceneObjects(sceneFilePath_);
    }
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.55f, 0.20f, 1.0f));
    if (ImGui::Button("Save & Play Level", ImVec2(-FLT_MIN, 26.0f))) {
        // 保存に失敗した場合は古いJSONを誤って起動しない。
        playRequest_ = SaveSceneObjects(sceneFilePath_);
    }
    ImGui::PopStyleColor();
    ImGui::TextDisabled("F5: reload during play / F6: play saved level");
    if (ImGui::Button("Clear Scene Objects", ImVec2(-FLT_MIN, 22.0f))) {
        ClearSceneObjects();
    }

    if (!sceneEditorStatus_.empty()) {
        ImGui::TextWrapped("%s", sceneEditorStatus_.c_str());
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ External Level Loader ]");
    ImGui::InputText("Level File", levelDataPath_, IM_ARRAYSIZE(levelDataPath_));
    if (ImGui::Button("Load Blender Level", ImVec2(-FLT_MIN, 24.0f))) {
        LoadLevelDataIntoScene(levelDataPath_);
    }
    ImGui::TextDisabled("Reads .json or level_editor.py .scene files with file_name / transform / collider.");

    if (!loadedLevelName_.empty() || !levelLoadMessages_.empty()) {
        if (ImGui::CollapsingHeader("Level Load Report", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Text("Level: %s", loadedLevelName_.empty() ? "(none)" : loadedLevelName_.c_str());
            if (ImGui::BeginTable("##LevelLoadStats", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Visited Nodes");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", levelLoadTotalNodes_);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("MESH Nodes");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", levelLoadMeshNodes_);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Placed");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.55f, 1.0f), "%d", levelLoadPlacedObjects_);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Failed");
                ImGui::TableSetColumnIndex(1);
                ImGui::TextColored(levelLoadFailedObjects_ > 0 ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f)
                                                               : ImVec4(0.75f, 0.75f, 0.75f, 1.0f),
                                   "%d", levelLoadFailedObjects_);

                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextUnformatted("Skipped");
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("%d", levelLoadSkippedObjects_);
                ImGui::EndTable();
            }

            if (ImGui::Button("Clear Load Report", ImVec2(-FLT_MIN, 22.0f))) {
                loadedLevelName_.clear();
                levelLoadTotalNodes_ = 0;
                levelLoadMeshNodes_ = 0;
                levelLoadPlacedObjects_ = 0;
                levelLoadFailedObjects_ = 0;
                levelLoadSkippedObjects_ = 0;
                levelLoadMessages_.clear();
            }

            if (!levelLoadMessages_.empty()) {
                if (ImGui::BeginChild("##LevelLoadMessages", ImVec2(-FLT_MIN, 92.0f), true)) {
                    for (const std::string &message : levelLoadMessages_) {
                        ImGui::TextWrapped("%s", message.c_str());
                    }
                }
                ImGui::EndChild();
            }
        }
    }

    // 配置済みオブジェクトの一覧。選択したものだけ下の Transform 編集対象になる。
    // ここでは名前と番号だけを表示し、細かい情報は選択後の詳細欄に出す。
    ImGui::Text("Objects: %d", static_cast<int>(sceneObjects_.size()));
    if (ImGui::BeginListBox("##SceneObjectList", ImVec2(-FLT_MIN, 96.0f))) {
        for (int i = 0; i < static_cast<int>(sceneObjects_.size()); ++i) {
            const bool selected = i == selectedSceneObjectIndex_;
            std::string label = std::to_string(i) + ": " + sceneObjects_[i].name;
            if (ImGui::Selectable(label.c_str(), selected)) {
                selectedSceneObjectIndex_ = i;
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndListBox();
    }

    if (selectedSceneObjectIndex_ < 0 || selectedSceneObjectIndex_ >= static_cast<int>(sceneObjects_.size())) {
        ImGui::TextDisabled("Select a scene object to edit its transform.");
        return;
    }

    SceneObject &selectedObject = sceneObjects_[selectedSceneObjectIndex_];
    ImGui::Text("Selected: %s", selectedObject.name.c_str());
    ImGui::TextWrapped("Asset: %s", selectedObject.assetPath.empty() ? "(none)" : selectedObject.assetPath.c_str());
    ImGui::Checkbox("Disabled", &selectedObject.disabled);

    // Transform は SceneObject 側の保存用データを直接編集する。
    // 実際の Object3d への反映は Update() 内で毎フレーム同期する。
    Engine::Transform &transform = selectedObject.transform;
    ImGui::DragFloat3("Position", &transform.translate.x, 0.05f, -50.0f, 50.0f, "%.2f");
    ImGui::DragFloat3("Rotation", &transform.rotate.x, 0.02f, -6.28318f, 6.28318f, "%.2f rad");
    ImGui::DragFloat3("Scale", &transform.scale.x, 0.02f, 0.01f, 20.0f, "%.2f");

    if (ImGui::CollapsingHeader("Collider", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enabled", &selectedObject.collider.enabled);
        if (selectedObject.collider.enabled) {
            if (selectedObject.collider.type.empty()) {
                selectedObject.collider.type = "BOX";
            }
            char colliderType[32] = {};
            strncpy_s(colliderType, selectedObject.collider.type.c_str(), _TRUNCATE);
            if (ImGui::InputText("Type", colliderType, IM_ARRAYSIZE(colliderType))) {
                selectedObject.collider.type = colliderType;
            }
            ImGui::DragFloat3("Center", &selectedObject.collider.center.x, 0.05f, -50.0f, 50.0f, "%.2f");
            ImGui::DragFloat3("Size", &selectedObject.collider.size.x, 0.05f, 0.01f, 50.0f, "%.2f");
            if (ImGui::Button("Fit Collider To Mesh", ImVec2(-FLT_MIN, 22.0f))) {
                Engine::Vector3 meshCenter{};
                Engine::Vector3 meshSize{};
                if (ReadObjLocalBounds(selectedObject.assetPath, meshCenter, meshSize)) {
                    // SceneObjectはエンジン座標のOBJを直接描画するため、ここでは軸変換せず格納する。
                    // ワールド拡縮・回転はBuildWorldCollisionBoxesで描画と同じTransformを適用する。
                    selectedObject.collider.center = meshCenter;
                    selectedObject.collider.size = meshSize;
                    sceneEditorStatus_ = "Collider fitted to OBJ bounds: " + selectedObject.name;
                } else {
                    sceneEditorStatus_ = "Collider fit failed: OBJ vertices could not be read.";
                }
            }
        }
    }

    if (ImGui::CollapsingHeader("SpawnPoint")) {
        ImGui::Checkbox("Spawn Enabled", &selectedObject.spawnPoint.enabled);
        if (selectedObject.spawnPoint.enabled) {
            if (selectedObject.spawnPoint.type.empty()) {
                selectedObject.spawnPoint.type = "Player";
            }
            char spawnType[64] = {};
            strncpy_s(spawnType, selectedObject.spawnPoint.type.c_str(), _TRUNCATE);
            if (ImGui::InputText("Spawn Type", spawnType, IM_ARRAYSIZE(spawnType))) {
                selectedObject.spawnPoint.type = spawnType;
            }
            ImGui::TextDisabled("Position uses this object's Transform.");
        }
    }

    // よく使う調整だけボタン化して、手入力の手間を減らす。
    if (ImGui::Button("Snap To Ground", ImVec2(halfWidth, 22.0f))) {
        transform.translate.y = 0.0f;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Transform", ImVec2(-FLT_MIN, 22.0f))) {
        transform = {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    }

    // 複製は選択中 SceneObject の assetPath と Transform を元にして新しく作る。
    // Object3d は共有せず、Model も読み直して所有関係を単純に保つ。
    if (ImGui::Button("Duplicate", ImVec2(halfWidth, 22.0f))) {
        const std::string path = selectedObject.assetPath;
        const Engine::Transform duplicateTransform = selectedObject.transform;
        std::string directory;
        std::string fileName;
        if (SplitModelPath(path, directory, fileName)) {
            SceneObject duplicate;
            duplicate.name = selectedObject.name + " Copy";
            duplicate.assetPath = path;
            duplicate.transform = duplicateTransform;
            duplicate.collider = selectedObject.collider;
            duplicate.transform.translate.x += 1.0f;
            duplicate.model = Engine::Model::CreateFromOBJ(dxCommon_, directory, fileName, textureManager_);
            if (duplicate.model) {
                duplicate.object = std::make_unique<Engine::Object3d>();
                duplicate.object->Initialize(object3dCommon_);
                duplicate.object->SetModel(duplicate.model.get());
                sceneObjects_.push_back(std::move(duplicate));
                selectedSceneObjectIndex_ = static_cast<int>(sceneObjects_.size()) - 1;
                sceneEditorStatus_ = "Duplicated scene object.";
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Selected", ImVec2(-FLT_MIN, 22.0f))) {
        sceneObjects_.erase(sceneObjects_.begin() + selectedSceneObjectIndex_);
        if (sceneObjects_.empty()) {
            selectedSceneObjectIndex_ = -1;
        } else {
            selectedSceneObjectIndex_ =
                std::clamp(selectedSceneObjectIndex_, 0, static_cast<int>(sceneObjects_.size()) - 1);
        }
        sceneEditorStatus_ = "Deleted scene object.";
    }
}

// モデルの選択とゲームへの適用を表示する。
void SkinningEditorController::DrawModelSelectionPanel(Player *player, Engine::Model *defaultObjModel) {
    EnsureAssetThumbnail(selectedModelIndex_);
    // ----------------------------------------------------------
    // [ Model Selection ] モデル選択コンボボックス
    // ----------------------------------------------------------
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Model Selection ]");

    {
        // modelNames_ の char* 配列を作成してコンボに渡す
        std::vector<const char *> modelNamePtrs;
        for (const auto &name : modelNames_) {
            modelNamePtrs.push_back(name.c_str());
        }

        if (!modelNamePtrs.empty()) {
            int tempIdx = selectedModelIndex_;
            if (ImGui::Combo("##ModelList", &tempIdx, modelNamePtrs.data(), static_cast<int>(modelNamePtrs.size()))) {
                if (tempIdx != selectedModelIndex_) {
                    ChangePreviewModel(tempIdx);
                }
            }
        }
    }

    // ゲームに反映ボタン (緑)
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.55f, 0.2f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.15f, 0.75f, 0.3f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.05f, 0.4f, 0.15f, 1.0f));
    if (ImGui::Button("Apply to Game Player", ImVec2(-FLT_MIN, 26))) {
        ApplyModelToPlayer(player, defaultObjModel);
    }
    ImGui::PopStyleColor(3);

    // OBJ モード中はスキニング操作が使えない旨を表示
    if (isObjPreviewMode_) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "[OBJ Mode] No skeleton / animation.");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Import a .gltf/.glb for rigging.");
    }

    // 現在ゲームに適用中のモデル名を緑で表示
    if (activeGameModelIndex_ >= 0 && activeGameModelIndex_ < static_cast<int>(modelNames_.size())) {
        ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, 1.0f), "Active: %s", modelNames_[activeGameModelIndex_].c_str());
    }

    if (selectedModelIndex_ >= 0 && selectedModelIndex_ < static_cast<int>(modelPaths_.size())) {
        const std::string fileName =
            GetDisplayFileName(modelPaths_[selectedModelIndex_], modelNames_[selectedModelIndex_]);
        const bool selectedHasThumbnail = selectedModelIndex_ < static_cast<int>(assetHasThumbnail_.size()) &&
                                          assetHasThumbnail_[selectedModelIndex_];
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Asset Inspector ]");
        ImGui::Text("Name: %s", fileName.c_str());
        ImGui::Text("Type: %s", GetModelAssetDisplayKind(selectedModelIndex_, objStartIndex_, gltfStartIndex_,
                                                         selectedHasThumbnail));
        ImGui::TextWrapped("Path: %s", modelPaths_[selectedModelIndex_].c_str());
        if (selectedModelIndex_ < static_cast<int>(assetHasThumbnail_.size()) &&
            assetHasThumbnail_[selectedModelIndex_] && textureManager_) {
            D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = assetThumbnailHandles_[selectedModelIndex_];
            ImTextureID textureId = reinterpret_cast<ImTextureID>(static_cast<uintptr_t>(gpuHandle.ptr));
            ImGui::Image(textureId, ImVec2(140.0f, 140.0f));
        }

        if (ImGui::Button("Place In Scene", ImVec2(-FLT_MIN, 26.0f))) {
            PlaceSelectedAssetInScene();
        }

        ImGui::Button("Drop Model To Scene", ImVec2(-FLT_MIN, 34.0f));
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload *payload = ImGui::AcceptDragDropPayload("MODEL_ASSET_INDEX")) {
                const int droppedIndex = *static_cast<const int *>(payload->Data);
                if (droppedIndex >= 0 && droppedIndex < static_cast<int>(modelPaths_.size())) {
                    ChangePreviewModel(droppedIndex);
                    PlaceAssetInScene(droppedIndex);
                    assetBrowserStatus_ = sceneEditorStatus_;
                }
            }
            ImGui::EndDragDropTarget();
        }
        ImGui::TextDisabled("Click to preview. Double-click, button, or drop to place static OBJ assets.");
    }

    DrawSceneObjectPanel();
}
