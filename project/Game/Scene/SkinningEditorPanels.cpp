#include "SkinningEditorController.h"
#include "MathConstants.h"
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

namespace {
using json = nlohmann::json;
}

// ==========================================================
//  SkinningEditorController::DrawImGuiTimeline
//  下パネル (Tools & Controls) に描画するタイムライン UI
// ==========================================================
void SkinningEditorController::DrawImGuiTimeline() {
    if (!skinnedObject_) {
        return;
    }

    // OBJ モードはスケルトン・タイムラインが存在しないため代替メッセージを表示
    if (isObjPreviewMode_) {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "[ OBJ Model - No Animation ]");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "This model is a static OBJ and does not support\n"
                                                           "skeletal animation or keyframe editing.\n\n"
                                                           "To add animations, export from Blender as .gltf or .glb.");
        return;
    }

    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Custom Motion Animation Timeline ]");

    auto *model = skinnedObject_->GetModel();
    float duration = model->GetMotionDuration();
    if (!std::isfinite(duration) || duration <= 0.0f) {
        duration = 0.001f;
    }
    float curTime = skinnedObject_->GetCurrentKeyframeTime();
    if (!std::isfinite(curTime)) {
        curTime = 0.0f;
        skinnedObject_->SetCurrentKeyframeTime(curTime);
    }
    bool playCustom = skinnedObject_->IsPlayCustomAnimation();

    // ----------------------------------------------------------
    // タイムラインシークスライダー (全幅)
    // ----------------------------------------------------------
    ImGui::PushItemWidth(-1.0f);
    if (ImGui::SliderFloat("##TimelineSlider", &curTime, 0.0f, duration, "Current Time: %.2f sec")) {
        skinnedObject_->SetCurrentKeyframeTime(curTime);
        if (!playCustom) {
            skinnedObject_->ApplyMotion(curTime); // 停止中はシークと同時に適用
        }
    }
    ImGui::PopItemWidth();
    ImGui::Text("Duration: %.2f sec", duration);

    // ----------------------------------------------------------
    // トラックのビジュアル描画 (キーフレームひし形・目盛り・再生カーソル)
    // ----------------------------------------------------------
    float width = ImGui::GetContentRegionAvail().x;
    ImDrawList *drawList = ImGui::GetWindowDrawList();
    ImVec2 cursorScreenPos = ImGui::GetCursorScreenPos();

    const float trackHeight = 22.0f;
    ImVec2 trackMin = cursorScreenPos;
    ImVec2 trackMax = ImVec2(trackMin.x + width, trackMin.y + trackHeight);

    // 背景トラック (暗いグレー)
    drawList->AddRectFilled(trackMin, trackMax, IM_COL32(40, 40, 42, 255), 4.0f);
    drawList->AddRect(trackMin, trackMax, IM_COL32(80, 80, 85, 255), 4.0f);

    // 目盛り (0.1 秒ごと / 0.5 秒は長め)
    for (float t = 0.0f; t <= duration; t += 0.1f) {
        float ratio = t / duration;
        float posX = trackMin.x + ratio * width;
        float lineLen = (std::fmod(t, 0.5f) < 0.01f || std::abs(t - duration) < 0.01f) ? 14.0f : 7.0f;
        drawList->AddLine(ImVec2(posX, trackMin.y), ImVec2(posX, trackMin.y + lineLen), IM_COL32(130, 130, 135, 255));
    }

    // キーフレームマーク (ひし形) の描画
    const auto &motionData = model->GetMotionData();
    std::vector<float> kfTimes;
    if (!motionData.jointAnimations.empty()) {
        for (const auto &kf : motionData.jointAnimations[0].keyframes) {
            kfTimes.push_back(kf.time);
        }
    }
    for (float kfTime : kfTimes) {
        float ratio = kfTime / duration;
        float posX = trackMin.x + ratio * width;
        ImVec2 center = ImVec2(posX, trackMin.y + trackHeight * 0.5f);
        float r = 6.0f;
        // ひし形内部 (ゴールド)
        drawList->AddQuadFilled(ImVec2(center.x, center.y - r), ImVec2(center.x + r, center.y),
                                ImVec2(center.x, center.y + r), ImVec2(center.x - r, center.y),
                                IM_COL32(255, 196, 0, 255));
        // ひし形輪郭 (白)
        drawList->AddQuad(ImVec2(center.x, center.y - r), ImVec2(center.x + r, center.y),
                          ImVec2(center.x, center.y + r), ImVec2(center.x - r, center.y), IM_COL32(255, 255, 255, 200));
    }

    // 再生時間カーソルの縦線 (赤)
    float currentRatio = curTime / duration;
    float cursorX = trackMin.x + currentRatio * width;
    drawList->AddLine(ImVec2(cursorX, trackMin.y - 3.0f), ImVec2(cursorX, trackMax.y + 3.0f),
                      IM_COL32(255, 60, 60, 255), 2.5f);
    drawList->AddTriangleFilled(ImVec2(cursorX - 5.0f, trackMin.y - 3.0f), ImVec2(cursorX + 5.0f, trackMin.y - 3.0f),
                                ImVec2(cursorX, trackMin.y + 4.0f), IM_COL32(255, 60, 60, 255));

    ImGui::Dummy(ImVec2(0.0f, trackHeight + 8.0f));

    // ----------------------------------------------------------
    // タイムライン詳細リスト (ジョイント別キーフレーム一覧)
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::BeginChild("KeyframeDetails", ImVec2(0, 0), true);
    ImGui::Columns(3, "TimelineColumns", false);
    ImGui::SetColumnWidth(0, 160.0f);
    ImGui::SetColumnWidth(1, width - 400.0f);
    ImGui::SetColumnWidth(2, 240.0f);

    // ヘッダー行
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Joint Name");
    ImGui::NextColumn();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Registered Keyframes (Click to jump / preview)");
    ImGui::NextColumn();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Current Trans / Rot (Euler)");
    ImGui::NextColumn();
    ImGui::Separator();

    // ジョイントごとの行
    const auto &joints = model->GetJoints();
    for (size_t i = 0; i < motionData.jointAnimations.size(); ++i) {
        const auto &anim = motionData.jointAnimations[i];

        // 選択中ジョイントはゴールドで強調
        if (static_cast<int>(i) == skinnedObject_->GetSelectedJointIndex()) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%s (Selected)", anim.name.c_str());
        } else {
            ImGui::Text("%s", anim.name.c_str());
        }
        ImGui::NextColumn();

        // キーフレームボタン (クリックで時間をシーク)
        if (anim.keyframes.empty()) {
            ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "No keyframes registered.");
        } else {
            for (size_t k = 0; k < anim.keyframes.size(); ++k) {
                char btnLabel[64];
                sprintf_s(btnLabel, "%.2fs##%d_%d", anim.keyframes[k].time, (int)i, (int)k);
                if (ImGui::Button(btnLabel, ImVec2(48, 20))) {
                    skinnedObject_->SetCurrentKeyframeTime(anim.keyframes[k].time);
                    skinnedObject_->ApplyMotion(anim.keyframes[k].time);
                }
                ImGui::SameLine();
            }
        }
        ImGui::NextColumn();

        // 現在の Translation / Rotation (度数法) を表示
        if (i < joints.size()) {
            const float rad2deg = 180.0f / Engine::Math::kPi;
            ImGui::Text("T:(%.1f, %.1f) R:(%.0f, %.0f, %.0f)", joints[i].translation.x, joints[i].translation.y,
                        joints[i].rotation.x * rad2deg, joints[i].rotation.y * rad2deg, joints[i].rotation.z * rad2deg);
        }
        ImGui::NextColumn();
        ImGui::Separator();
    }
    ImGui::EndChild();
}

// ==========================================================
//  SkinningEditorController::DrawImGuiSidePanel
//  右パネル (Skinning Editor) の内容を描画する
// 設定パネルの表示順を管理する。操作ごとの内容は専用パネルへ分ける。
void SkinningEditorController::DrawImGuiSidePanel(Engine::Camera *camera, Player *player,
                                                  Engine::Model *defaultObjModel) {
    if (!skinnedObject_) {
        return;
    }
    DrawModelSelectionPanel(player, defaultObjModel);
    DrawAnimationSelectionPanel();
    DrawSkinnedMeshSettingsPanel();
    DrawWeaponSettingsPanel();
    DrawCameraPresetPanel(camera);
    DrawMotionEditorPanel();
    DrawBoneTransformPanel();
}

// モーションの一覧とブレンド先を選ぶ。
void SkinningEditorController::DrawAnimationSelectionPanel() {
    // ----------------------------------------------------------
    // [ Animation Selection ] アニメーション (モーション) 選択
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Animation Selection ]");

    {
        auto *previewModel = skinnedObject_->GetModel();
        if (previewModel) {
            const auto &motions = previewModel->GetMotions();
            if (!motions.empty()) {
                // モーション名リストの構築 (name フィールドが空なら "Motion_N" で代替)
                std::vector<std::string> motionNames;
                for (size_t i = 0; i < motions.size(); ++i) {
                    motionNames.push_back(motions[i].name.empty() ? ("Motion_" + std::to_string(i)) : motions[i].name);
                }
                std::vector<const char *> motionNamePtrs;
                for (const auto &n : motionNames) {
                    motionNamePtrs.push_back(n.c_str());
                }

                int currentAnimIdx = previewModel->GetActiveMotionIndex();
                if (currentAnimIdx < 0) {
                    currentAnimIdx = 0;
                }

                if (ImGui::Combo("##AnimList", &currentAnimIdx, motionNamePtrs.data(),
                                 static_cast<int>(motionNamePtrs.size()))) {
                    previewModel->SetActiveMotionIndex(currentAnimIdx);
                    // glTF アニメーション再生：Custom Animation ON / Test Animation OFF に切り替え
                    skinnedObject_->SetPlayCustomAnimation(true);
                    skinnedObject_->SetPlayAnimation(false);
                }

                ImGui::Text("Total Motions: %d", static_cast<int>(motions.size()));
                if (currentAnimIdx >= 0 && currentAnimIdx < static_cast<int>(motions.size())) {
                    ImGui::Text("Duration: %.2f sec", motions[currentAnimIdx].duration);
                }

                // Animation blend preview. A/B poses are evaluated at the same time and blended each frame.
                if (blendTargetMotionIndex_ < 0 || blendTargetMotionIndex_ >= static_cast<int>(motions.size())) {
                    blendTargetMotionIndex_ = currentAnimIdx;
                }
                ImGui::Combo("Blend Target", &blendTargetMotionIndex_, motionNamePtrs.data(),
                             static_cast<int>(motionNamePtrs.size()));
                ImGui::SliderFloat("Blend Duration", &blendDuration_, 0.05f, 2.0f, "%.2f sec");
                if (ImGui::Button("Blend To Target", ImVec2(-FLT_MIN, 24))) {
                    skinnedObject_->StartMotionBlend(blendTargetMotionIndex_, blendDuration_);
                    motionStatus_ = "Animation blend started";
                }
                if (skinnedObject_->IsMotionBlending()) {
                    ImGui::Text("Blend Rate: %.2f", skinnedObject_->GetBlendRate());
                }
            } else {
                ImGui::TextColored(ImVec4(0.55f, 0.55f, 0.55f, 1.0f), "No animations in this model.");
            }
        }
    }
}

// 再生速度、スケルトン表示、手元の発生設定を調整する。
void SkinningEditorController::DrawSkinnedMeshSettingsPanel() {
    // ----------------------------------------------------------
    // [ Skinned Mesh Settings ] スキニングメッシュ設定
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Skinned Mesh Settings ]");

    bool playAnim = skinnedObject_->IsPlayAnimation();
    if (ImGui::Checkbox("Play Test Animation", &playAnim)) {
        skinnedObject_->SetPlayAnimation(playAnim);
    }
    ImGui::Checkbox("Use Model Texture", &usePreviewModelTexture_);
    if (!usePreviewModelTexture_) {
        ImGui::TextDisabled("Texture preview is OFF (neutral white material).");
    }

    float speed = skinnedObject_->GetAnimationSpeed();
    if (ImGui::SliderFloat("Anim Speed", &speed, 0.0f, 3.0f, "%.2f")) {
        skinnedObject_->SetAnimationSpeed(speed);
    }

    bool showSkeleton = skinnedObject_->IsShowSkeleton();
    if (ImGui::Checkbox("Show Skeleton Bones", &showSkeleton)) {
        skinnedObject_->SetShowSkeleton(showSkeleton);
    }

    bool showJointAxes = skinnedObject_->IsShowJointAxes();
    if (ImGui::Checkbox("Show Selected Bone Axes", &showJointAxes)) {
        skinnedObject_->SetShowJointAxes(showJointAxes);
    }

    bool showJointNames = skinnedObject_->IsShowJointNames();
    if (ImGui::Checkbox("Show Joint Names", &showJointNames)) {
        skinnedObject_->SetShowJointNames(showJointNames);
    }

    const size_t expectedBoneCount = skinnedObject_->GetExpectedBoneCount();
    const size_t drawnBoneCount = skinnedObject_->GetLastDrawnBoneCount();
    const ImVec4 boneCountColor =
        drawnBoneCount == expectedBoneCount ? ImVec4(0.35f, 0.90f, 0.48f, 1.0f) : ImVec4(1.0f, 0.42f, 0.28f, 1.0f);
    ImGui::Text("Skeleton: %zu joints / %zu bones", skinnedObject_->GetSkeletonJointCount(), expectedBoneCount);
    ImGui::TextColored(boneCountColor, "Rendered Bones: %zu / %zu", drawnBoneCount, expectedBoneCount);

    // 手ジョイントの位置をエミッターとして使う評価課題用の確認機能。
    if (ImGui::Checkbox("Emit Particles From Left Hand", &emitHandParticles_)) {
        handParticleTimer_ = 0.0f;
        handParticleJointIndex_ = -1;
    }
    if (emitHandParticles_) {
        const int resolvedJoint =
            handParticleJointIndex_ >= 0
                ? handParticleJointIndex_
                : skinnedObject_->FindJointIndexByNameHints({"left_hand", "lefthand", "hand_l", "l_hand", "hand.l",
                                                             "mixamorig:lefthand", "mixamorig_left_hand"});
        if (resolvedJoint >= 0 && resolvedJoint < static_cast<int>(skinnedObject_->GetModel()->GetJoints().size())) {
            ImGui::Text("Emitter Joint: %s", skinnedObject_->GetModel()->GetJoints()[resolvedJoint].name.c_str());
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), "Emitter Joint: not found");
        }
    }
}

// 手に装備するモデルと取付姿勢を調整する。
void SkinningEditorController::DrawWeaponSettingsPanel() {
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "[ Right Hand Weapon ]");
    if (ImGui::Checkbox("Equip Right Hand Weapon", &showEquippedWeapon_)) {
        weaponHandJointIndex_ = -1;
    }

    const char *selectedWeaponName =
        selectedWeaponIndex_ >= 0 && selectedWeaponIndex_ < static_cast<int>(weaponNames_.size())
            ? weaponNames_[selectedWeaponIndex_].c_str()
            : "No weapon";
    if (ImGui::BeginCombo("Weapon Model", selectedWeaponName)) {
        for (int index = 0; index < static_cast<int>(weaponNames_.size()); ++index) {
            const bool selected = index == selectedWeaponIndex_;
            if (ImGui::Selectable(weaponNames_[index].c_str(), selected)) {
                selectedWeaponIndex_ = index;
                LoadSelectedWeapon();
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    const float weaponButtonWidth = ImGui::GetContentRegionAvail().x * 0.5f;
    if (ImGui::Button("Refresh Weapon List", ImVec2(weaponButtonWidth, 24.0f))) {
        ScanWeaponModels();
        if (!weaponPaths_.empty()) {
            LoadSelectedWeapon();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload Weapon", ImVec2(-FLT_MIN, 24.0f))) {
        LoadSelectedWeapon();
    }
    ImGui::TextWrapped("%s", weaponStatus_.c_str());
    bool weaponPoseChanged =
        ImGui::DragFloat3("Weapon Position", &weaponAttachmentTransform_.translate.x, 0.01f, -5.0f, 5.0f, "%.2f");
    weaponPoseChanged |= ImGui::DragFloat3("Weapon Rotation", &weaponAttachmentTransform_.rotate.x, 0.01f, -6.2832f,
                                           6.2832f, "%.2f rad");
    weaponPoseChanged |=
        ImGui::DragFloat3("Weapon Scale", &weaponAttachmentTransform_.scale.x, 0.01f, 0.01f, 5.0f, "%.2f");
    weaponPoseChanged |= ImGui::DragFloat3("Weapon Grip Point", &weaponGripPoint_.x, 0.01f, -10.0f, 10.0f, "%.2f");
    if (ImGui::Button("Reset Weapon Transform", ImVec2(-FLT_MIN, 24.0f))) {
        weaponAttachmentTransform_ = {{0.35f, 0.35f, 0.35f}, {Engine::Math::kHalfPi, 0.0f, 0.55f}, {0.0f, 0.0f, 0.0f}};
        // 柄の端ではなく握りの中央が右手ジョイントへ重なる位置。
        weaponGripPoint_ = {0.0f, -0.25f, 0.0f};
        weaponPoseChanged = true;
    }
    if (ImGui::Button("Recommended Sword Pose", ImVec2(-FLT_MIN, 24.0f))) {
        weaponAttachmentTransform_ = {{0.35f, 0.35f, 0.35f}, {Engine::Math::kHalfPi, 0.0f, 0.55f}, {0.0f, 0.0f, 0.0f}};
        // 柄の端ではなく握りの中央が右手ジョイントへ重なる位置。
        weaponGripPoint_ = {0.0f, -0.25f, 0.0f};
        weaponPoseChanged = true;
    }
    ImGui::TextDisabled("90-degree correction presets:");
    if (ImGui::Button("Rotate Z +90", ImVec2(weaponButtonWidth, 22.0f))) {
        weaponAttachmentTransform_.rotate = {0.0f, 0.0f, Engine::Math::kHalfPi};
        weaponPoseChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Rotate Z -90", ImVec2(-FLT_MIN, 22.0f))) {
        weaponAttachmentTransform_.rotate = {0.0f, 0.0f, -1.5707963f};
        weaponPoseChanged = true;
    }
    if (ImGui::Button("Rotate X +90", ImVec2(weaponButtonWidth, 22.0f))) {
        weaponAttachmentTransform_.rotate = {Engine::Math::kHalfPi, 0.0f, 0.0f};
        weaponPoseChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Rotate X -90", ImVec2(-FLT_MIN, 22.0f))) {
        weaponAttachmentTransform_.rotate = {-1.5707963f, 0.0f, 0.0f};
        weaponPoseChanged = true;
    }
    if (ImGui::Button("Rotate Y +90", ImVec2(weaponButtonWidth, 22.0f))) {
        weaponAttachmentTransform_.rotate = {0.0f, Engine::Math::kHalfPi, 0.0f};
        weaponPoseChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Rotate Y -90", ImVec2(-FLT_MIN, 22.0f))) {
        weaponAttachmentTransform_.rotate = {0.0f, -1.5707963f, 0.0f};
        weaponPoseChanged = true;
    }
    if (weaponPoseChanged) {
        SaveWeaponAttachmentSettings();
    }

    if (ImGui::Button("Reset to T-Pose", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->GetModel()->ResetPose();
    }
}

// モデルを確認するための視点と操作ガイドを表示する。
void SkinningEditorController::DrawCameraPresetPanel(Engine::Camera *camera) {
    // ----------------------------------------------------------
    // [ Camera Presets ] Blender スタイルのカメラプリセット
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Camera Presets (Blender Style) ]");

    float halfW = ImGui::GetContentRegionAvail().x * 0.5f;
    if (ImGui::Button("Focus Model", ImVec2(halfW, 24))) {
        camera->SetTarget({0.0f, 1.0f, 0.0f});
        camera->SetDistance(3.5f);
        camera->SetRotation({0.1f, 0.0f, 0.0f}); // ほぼ正面
    }
    ImGui::SameLine();
    if (ImGui::Button("Front View", ImVec2(-FLT_MIN, 24))) {
        camera->SetTarget({0.0f, 1.0f, 0.0f});
        camera->SetDistance(3.5f);
        camera->SetRotation({0.0f, 0.0f, 0.0f}); // 完全正面
    }
    if (ImGui::Button("Side View", ImVec2(halfW, 24))) {
        camera->SetTarget({0.0f, 1.0f, 0.0f});
        camera->SetDistance(3.5f);
        camera->SetRotation({0.0f, 1.5708f, 0.0f}); // 右横
    }
    ImGui::SameLine();
    if (ImGui::Button("Top View", ImVec2(-FLT_MIN, 24))) {
        camera->SetTarget({0.0f, 1.0f, 0.0f});
        camera->SetDistance(3.5f);
        camera->SetRotation({1.5708f, 0.0f, 0.0f}); // 真上
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Controls / Guide", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BulletText("MMB drag: Orbit camera");
        ImGui::BulletText("Shift + MMB drag: Pan camera");
        ImGui::BulletText("Mouse wheel: Zoom");
        ImGui::BulletText("Left click a joint: Select bone");
        ImGui::BulletText("Timeline diamond: Jump to keyframe");
        ImGui::BulletText("Right stick: Orbit camera (Xbox)");
        ImGui::BulletText("Left stick: Pan camera (Xbox)");
        ImGui::BulletText("LB / RB: Zoom camera (Xbox)");
        ImGui::TextWrapped("The weapon follows the right-hand joint. "
                           "The GPU emitter follows the left-hand joint.");
    }
}

// キーフレームの作成・保存・読込を表示する。
void SkinningEditorController::DrawMotionEditorPanel() {
    // ----------------------------------------------------------
    // [ Custom Motion Editor ] 手動キーフレームエディタ
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Custom Motion Editor ]");

    bool playCustom = skinnedObject_->IsPlayCustomAnimation();
    if (ImGui::Checkbox("Play Custom Motion", &playCustom)) {
        skinnedObject_->SetPlayCustomAnimation(playCustom);
        if (playCustom) {
            skinnedObject_->SetPlayAnimation(false); // テストアニメーションと排他
        }
    }

    if (ImGui::InputText("Motion Name", motionName_, IM_ARRAYSIZE(motionName_))) {
        skinnedObject_->GetModel()->SetActiveMotionName(motionName_);
    }

    float duration = skinnedObject_->GetModel()->GetMotionDuration();
    if (ImGui::InputFloat("Motion Duration", &duration, 0.1f, 1.0f, "%.2f")) {
        if (duration < 0.1f) {
            duration = 0.1f;
        }
        skinnedObject_->GetModel()->SetMotionDuration(duration);
    }

    float curTime = skinnedObject_->GetCurrentKeyframeTime();
    if (ImGui::SliderFloat("Timeline Time", &curTime, 0.0f, duration, "%.2f sec")) {
        skinnedObject_->SetCurrentKeyframeTime(curTime);
        if (!playCustom) {
            skinnedObject_->ApplyMotion(curTime);
        }
    }

    if (ImGui::Button("Add Keyframe (Current Pose)", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->AddKeyframe(curTime);
        motionStatus_ = "Keyframe added at " + std::to_string(curTime) + " sec";
    }
    if (ImGui::Button("Clear All Keyframes", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->ClearKeyframes();
        motionStatus_ = "Cleared all keyframes";
    }
    if (ImGui::Button("New Empty Motion", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->ClearKeyframes();
        skinnedObject_->GetModel()->SetActiveMotionName(motionName_);
        skinnedObject_->SetCurrentKeyframeTime(0.0f);
        skinnedObject_->ApplyMotion(0.0f);
        motionStatus_ = "Started a new empty motion";
    }
    if (ImGui::Button("Generate Walk Preset", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->GenerateWalkPreset();
        strncpy_s(motionName_, "WalkPreset", _TRUNCATE);
        skinnedObject_->GetModel()->SetActiveMotionName(motionName_);
        motionStatus_ = "Generated walk preset";
    }
    if (ImGui::Button("Generate Run Preset", ImVec2(-FLT_MIN, 24))) {
        skinnedObject_->GenerateRunPreset();
        strncpy_s(motionName_, "RunPreset", _TRUNCATE);
        skinnedObject_->GetModel()->SetActiveMotionName(motionName_);
        motionStatus_ = "Generated run preset";
    }

    ImGui::InputText("Motion Path", motionPath_, IM_ARRAYSIZE(motionPath_));

    float saveLoadW = ImGui::GetContentRegionAvail().x * 0.5f;
    if (ImGui::Button("Save Motion to File", ImVec2(saveLoadW, 24))) {
        skinnedObject_->GetModel()->SetActiveMotionName(motionName_);
        if (skinnedObject_->SaveMotion(motionPath_)) {
            hasCustomMotionFile_ = true;
            motionStatus_ = std::string("Saved: ") + motionPath_;
        } else {
            motionStatus_ = std::string("Save failed: ") + motionPath_;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Motion from File", ImVec2(-FLT_MIN, 24))) {
        if (skinnedObject_->LoadMotion(motionPath_)) {
            hasCustomMotionFile_ = true;
            const std::string &loadedName = skinnedObject_->GetModel()->GetActiveMotionName();
            strncpy_s(motionName_, loadedName.c_str(), _TRUNCATE);
            skinnedObject_->SetCurrentKeyframeTime(0.0f);
            motionStatus_ = std::string("Loaded: ") + motionPath_;
        } else {
            motionStatus_ = std::string("Load failed: ") + motionPath_;
        }
    }
    if (!motionStatus_.empty()) {
        ImGui::TextWrapped("%s", motionStatus_.c_str());
    }
}

// 選んだ関節のローカル姿勢を編集する。
void SkinningEditorController::DrawBoneTransformPanel() {
    // ----------------------------------------------------------
    // [ Bone Transformations ] ボーン選択と回転・平行移動の手動調整
    // ----------------------------------------------------------
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[ Bone Transformations ]");

    Engine::SkinnedModel *editableModel = skinnedObject_->GetModel();
    const auto &joints = editableModel->GetJoints();
    int selectedJoint = skinnedObject_->GetSelectedJointIndex();

    // ジョイント名のドロップダウンリスト
    std::vector<const char *> jointNames;
    for (const auto &j : joints) {
        jointNames.push_back(j.name.c_str());
    }
    if (ImGui::Combo("Select Bone", &selectedJoint, jointNames.data(), static_cast<int>(jointNames.size()))) {
        skinnedObject_->SetSelectedJointIndex(selectedJoint);
    }

    if (selectedJoint >= 0 && selectedJoint < static_cast<int>(joints.size())) {
        const auto &joint = joints[selectedJoint];
        Engine::Vector3 editedTranslation = joint.translation;
        Engine::Vector3 editedRotation = joint.rotation;
        Engine::Vector3 editedScale = joint.scale;
        bool transformChanged = false;

        ImGui::Text("Index: %d | Parent: %d | Children: %d", selectedJoint, joint.parentIndex,
                    static_cast<int>(joint.childIndices.size()));
        ImGui::Separator();

        // 回転スライダー (ラジアン ↔ 度数法 で変換して表示)
        const float deg2rad = Engine::Math::kPi / 180.0f;
        const float rad2deg = 180.0f / Engine::Math::kPi;
        Engine::Vector3 rotDeg = {joint.rotation.x * rad2deg, joint.rotation.y * rad2deg, joint.rotation.z * rad2deg};

        ImGui::Text("Rotation (Degrees):");
        if (ImGui::SliderFloat("Rot X", &rotDeg.x, -180.0f, 180.0f, "%.1f")) {
            editedRotation.x = rotDeg.x * deg2rad;
            transformChanged = true;
        }
        if (ImGui::SliderFloat("Rot Y", &rotDeg.y, -180.0f, 180.0f, "%.1f")) {
            editedRotation.y = rotDeg.y * deg2rad;
            transformChanged = true;
        }
        if (ImGui::SliderFloat("Rot Z", &rotDeg.z, -180.0f, 180.0f, "%.1f")) {
            editedRotation.z = rotDeg.z * deg2rad;
            transformChanged = true;
        }

        ImGui::Separator();
        ImGui::Text("Translation Offset:");
        transformChanged |= ImGui::DragFloat3("Translate", &editedTranslation.x, 0.01f, -2.0f, 2.0f, "%.3f");

        ImGui::Text("Scale:");
        transformChanged |= ImGui::DragFloat3("Scale", &editedScale.x, 0.01f, 0.1f, 5.0f, "%.3f");
        if (transformChanged) {
            editableModel->SetJointLocalTransform(static_cast<size_t>(selectedJoint), editedTranslation, editedRotation,
                                                  editedScale);
        }
    } else {
        ImGui::Text("No bone selected.");
    }
}
