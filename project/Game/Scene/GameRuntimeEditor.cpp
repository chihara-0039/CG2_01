#include "EditorWorkspaceLayout.h"
#include "../Stage/StageEditorLabels.h"
// デバッグビルド専用の編集UIを、ゲーム進行処理から分離する。
#include "GameRuntime.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <vector>
#include "externals/imgui/imgui.h"
#include "externals/imgui/imgui_impl_dx12.h"
#include "externals/imgui/imgui_impl_win32.h"

namespace {
// エディタの各パネル寸法をまとめ、画面サイズ変更時の計算を一か所に保つ。
using EditorLayout = EditorWorkspaceLayout;

// パネルと描画側で共有する寸法へ、現在の編集モードを渡す。
EditorLayout MakeEditorLayout(const ImVec2 &displaySize, bool stageEditor) {
    return EditorWorkspaceLayout::Make(displaySize.x, displaySize.y, stageEditor);
}

} // namespace

#ifndef NDEBUG
// 嵐の発生・雨・雷などを調整するGUIを表示する。
void GameRuntime::DrawStormEffectEditorImGui() {
    if (particleManager_) {
        stormEffectEditor_.Draw(*particleManager_, effectPreviewPosition_);
    }
}

// エフェクト確認に必要な設定と保存操作をGUIへまとめる。
void GameRuntime::DrawEffectPreviewEditorImGui() {
    HitEffectEditorView::Context context{particleManager_.get(),
                                         camera_.get(),
                                         effectPreviewPosition_,
                                         effectPreviewAutoPlay_,
                                         effectPreviewInterval_,
                                         effectPreviewShowGPUParticleSphere_,
                                         effectPreviewMirrorSlash_,
                                         effectPreviewStormMode_,
                                         effectPresetIncludeInShowcase_,
                                         effectPreviewBurstCount_,
                                         effectPreviewBurstRadius_,
                                         effectPreviewHitSettings_,
                                         effectPresetNameBuffer_,
                                         effectPresetNames_,
                                         effectPresetSelectedIndex_,
                                         effectPresetStatus_,
                                         [this]() { DrawStormEffectEditorImGui(); },
                                         [this]() { EmitEffectPreviewBurst(); },
                                         [this]() { LoadEffectPresetNames(); },
                                         [this](const std::string &name) { return SaveEffectPreset(name); },
                                         [this](const std::string &name) { return LoadEffectPreset(name); }};
    hitEffectEditorView_.Draw(context);
}

// モード選択・階層・各種エディタのパネルを構築する。
void GameRuntime::UpdateImGui() {
    ImGuiIO &io = ImGui::GetIO();
    const EditorLayout layout = MakeEditorLayout(io.DisplaySize, currentMode_ == AppMode::StageEditor);
    camera_->SetAspectRatio(layout.viewportWidth / layout.viewportHeight);

    const bool isStageToolMode = (currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlayBlockPlace);
    const bool stageWorkspace = currentMode_ == AppMode::StageEditor;
    if (stageWorkspace) {
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {.055f, .080f, .105f, 1});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, {.080f, .115f, .145f, 1});
        ImGui::PushStyleColor(ImGuiCol_FrameBg, {.11f, .17f, .22f, 1});
        ImGui::PushStyleColor(ImGuiCol_Button, {.14f, .25f, .33f, 1});
        ImGui::PushStyleColor(ImGuiCol_Header, {.14f, .28f, .36f, 1});
        ImGui::PushStyleColor(ImGuiCol_Tab, {.10f, .20f, .27f, 1});
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10, 9});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {7, 4});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8, 6});
    }

    DrawEditorToolbarImGui(layout);

    DrawEditorNavigationImGui(layout);

    if (isStageToolMode) {
        stageEditorController_.DrawImGui(stageMap_, stageRenderer_.get(), mapCursor_.get(), player_.get());
    }

    if (currentMode_ == AppMode::EffectPreview) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - layout.rightPanelWidth, layout.toolbarHeight),
                                ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(layout.rightPanelWidth, layout.sidePanelHeight), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(1.0f);
        ImGui::Begin("Effect Editor", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        DrawEffectPreviewEditorImGui();
        ImGui::End();
    }

    DrawEditorBottomImGui(layout);

    if (currentMode_ == AppMode::SkinningEditor && skinningEditorInitialized_ && skinningEditor_.HasPreviewObject()) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - layout.rightPanelWidth, layout.toolbarHeight),
                                ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(layout.rightPanelWidth, layout.sidePanelHeight), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(1.0f);
        ImGui::Begin("Skinning Editor", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        skinningEditor_.DrawImGuiSidePanel(camera_.get(), player_.get(), models_[2].get());
        ImGui::End();
    }

    const bool hasDedicatedInspector =
        currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::EffectPreview ||
        (currentMode_ == AppMode::SkinningEditor && skinningEditorInitialized_ && skinningEditor_.HasPreviewObject());
    if (!hasDedicatedInspector) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - layout.rightPanelWidth, layout.toolbarHeight),
                                ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(layout.rightPanelWidth, layout.sidePanelHeight), ImGuiCond_Always);
        ImGui::Begin("Inspector", nullptr, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "[ Inspector ]");
        ImGui::Text("Mode: %d", static_cast<int>(currentMode_));
        ImGui::Separator();
        ImGui::TextWrapped("Select an editor mode to inspect and edit its properties.");
        ImGui::End();
    }
    if (stageWorkspace) {
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(6);
    }
    // 固定パネルを描いた後に調整画面を出し、左右のパレットに隠れないようにする。
    DrawAdjustmentEditor();
}
#endif // !NDEBUG
