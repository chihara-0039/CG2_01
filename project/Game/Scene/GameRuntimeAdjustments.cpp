#include "GameRuntime.h"
#include <algorithm>
#include "../../Tests/AdjustmentRuntimeChecks.h"
#ifndef NDEBUG
#include "externals/imgui/imgui.h"
#endif

// ディスク確認は毎フレーム行わず、外部ファイルを変更した時だけ実機能へ反映する。
void GameRuntime::UpdateExternalAdjustments() {
    constexpr auto kFilePollInterval = std::chrono::seconds(1);
    const auto now = std::chrono::steady_clock::now();
    if (now < nextAdjustmentReload_) {
        return;
    }
    nextAdjustmentReload_ = now + kFilePollInterval;
    if (adjustments_.ReloadIfChanged()) {
        ApplyAdjustments();
    }
}

// 読込・編集に成功した時だけ、各機能へ検証済みの値を渡す。
void GameRuntime::ApplyAdjustments() {
    stageMap_.ApplyCellTuning(adjustments_.StageCells());
    backupMap_.ApplyCellTuning(adjustments_.StageCells());
    if (camera_) {
        camera_->ApplyEditorTuning(adjustments_.EditorCamera());
    }
    if (player_) {
        player_->ApplyTuning(adjustments_.Player());
    }
    gameplayCameraController_.ApplyTuning(adjustments_.Camera(), adjustments_.CameraPresets(), adjustments_.DefaultCamera());
    if (particleManager_) {
        particleManager_->SetAppearance(adjustments_.Particles());
        particleManager_->SetMotionTuning(adjustments_.ParticleMotion());
        particleManager_->SetEmissionTuning(adjustments_.ParticleEmission());
    }
    if (stageRenderer_) {
        stageRenderer_->ApplyTurnTuning(adjustments_.Rotation());
    }
}

// 通常の起動では走らない、ファイルから実機能までの結合テスト。
void GameRuntime::VerifyExternalAdjustments() {
    const bool success = VerifyAdjustmentRuntime(adjustments_, *player_, gameplayCameraController_, *camera_,
                                                 [this]() { ApplyAdjustments(); });
    PostQuitMessage(success ? 0 : 3);
}

#ifndef NDEBUG
// Debug/Developmentの共通ツールバーから開き、同じ定義で編集と保存を行う。
void GameRuntime::DrawAdjustmentEditor() {
    constexpr float kWindowWidth = 740;
    constexpr float kWindowHeight = 620;
    constexpr float kValueFieldWidth = 180;
    constexpr float kIntegerDragSpeed = .2f;
    constexpr float kFloatDragSteps = 1000;
    if (!showAdjustmentEditor_) {
        return;
    }
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({display.x * .5f, display.y * .5f}, ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize({kWindowWidth, kWindowHeight}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowBgAlpha(1);
    if (!ImGui::Begin("ゲーム調整 / 外部ファイル", &showAdjustmentEditor_)) {
        ImGui::End();
        return;
    }
    if (ImGui::IsWindowAppearing()) {
        ImGui::SetWindowFocus();
    }
    ImGui::TextWrapped(
        "数値を変えると実行中のゲームへ反映します。外部ファイルの変更も約1秒で検出します。Altを押しながら操作してください。");
    ImGui::TextWrapped("移動は60Hz基準。回転時間は次の回転から、開始画角は次のステージ開始から反映します。");
    ImGui::Text("%s%s", GameAdjustments::kFile, adjustments_.Store().IsDirty() ? "  * 未保存" : "");
    if (ImGui::Button("保存")) {
        adjustments_.Save();
    }
    ImGui::SameLine();
    if (ImGui::Button("再読込")) {
        if (adjustments_.Store().IsDirty()) {
            ImGui::OpenPopup("未保存の変更を破棄して再読込？");
        } else if (adjustments_.Load()) {
            ApplyAdjustments();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("初期値に戻す")) {
        ImGui::OpenPopup("すべての数値を初期値に戻す？");
    }
    if (ImGui::BeginPopupModal("未保存の変更を破棄して再読込？", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("ファイルの検証に失敗した場合、現在の調整値は保持します。");
        if (ImGui::Button("再読込する")) {
            if (adjustments_.Load()) {
                ApplyAdjustments();
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("キャンセル")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("すべての数値を初期値に戻す？", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("保存ボタンを押すまではファイルを変更しません。");
        if (ImGui::Button("初期値に戻す")) {
            adjustments_.Reset();
            ApplyAdjustments();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("キャンセル")) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::Button("開始画角を現在のプレイ画面へ適用") && player_ &&
        (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace)) {
        gameplayCameraController_.ReapplyPreset(camera_.get(), player_.get(), stageMap_);
    }
    ImGui::TextWrapped("%s", adjustments_.Store().Status().c_str());
    static ImGuiTextFilter filter;
    ImGui::TextUnformatted("項目を検索（名前・キー・グループ）");
    filter.Draw("##AdjustmentFilter", -1);
    ImGui::Separator();
    ImGui::BeginChild("AdjustmentFields", {0, 0});
    const auto &definitions = adjustments_.Store().Definitions();
    std::string group;
    bool groupOpen = false, changed = false;
    for (size_t i = 0; i < definitions.size(); ++i) {
        const auto &d = definitions[i];
        if (!filter.PassFilter((d.group + " " + d.key + " " + d.label).c_str())) {
            continue;
        }
        if (d.group != group) {
            group = d.group;
            const std::pair<const char *, const char *> names[] = {
                {"player", "プレイヤーの移動・アクション"},
                {"editor_camera", "編集カメラの感度"},
                {"stage_cells", "足場ギミック・敵の行動"},
                {"particle_motion", "粒子の軌道・拡縮・回転"},
                {"particle_landing_dust", "粒子の発生 / 着地の煙"},
                {"particle_storm_rain_splash", "粒子の発生 / 雨しぶき"},
                {"particle_snow_impact", "粒子の発生 / 雪"},
                {"particle_surface_contact", "粒子の発生 / 足元"},
                {"particle_stone_debris", "粒子の発生 / 回転の煙と石片"},
                {"particle_firework_burst", "粒子の発生 / 花火"},
                {"camera_controls", "カメラの操作感度・注視点"},
                {"island_rotation", "島の回転時間"},
                {"camera_default", "未登録ステージの開始画角"},
                {"camera_stage_0", "開始画角 / チュートリアル"},
                {"camera_stage_1", "開始画角 / 標準ステージ1"},
                {"camera_stage_2", "開始画角 / 標準ステージ2"},
                {"camera_stage_3", "開始画角 / 標準ステージ3"},
                {"camera_stage_7", "開始画角 / 探検ステージ"},
                {"camera_stage_8", "開始画角 / 大型ステージ"},
                {"footstep_dirt", "足元の粒子 / 土"},
                {"footstep_stone", "足元の粒子 / 石"},
                {"footstep_snow", "足元の粒子 / 雪"},
                {"footstep_ice", "足元の粒子 / 氷"},
                {"footstep_wet", "足元の粒子 / 水"},
                {"firework_palette_0", "花火の配色 / オレンジ"},
                {"firework_palette_1", "花火の配色 / 青"},
                {"firework_palette_2", "花火の配色 / ピンク"},
                {"firework_palette_3", "花火の配色 / 緑"}};
            const auto name = std::find_if(std::begin(names), std::end(names), [&](const auto &entry) { return group == entry.first; });
            const auto title = std::string(name != std::end(names) ? name->second : group) + "###" + group;
            groupOpen = ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
        }
        if (!groupOpen) {
            continue;
        }
        ImGui::PushID(static_cast<int>(i));
        bool edited = false;
        double value = adjustments_.Store().Value(i);
        ImGui::SetNextItemWidth(kValueFieldWidth);
        if (d.integer) {
            int frames = static_cast<int>(value);
            edited = ImGui::DragInt("##value", &frames, kIntegerDragSpeed, static_cast<int>(d.minimum),
                                    static_cast<int>(d.maximum), "%d", ImGuiSliderFlags_AlwaysClamp);
            value = frames;
        } else {
            float number = static_cast<float>(value);
            edited = ImGui::DragFloat("##value", &number, static_cast<float>((d.maximum - d.minimum) / kFloatDragSteps),
                                      static_cast<float>(d.minimum), static_cast<float>(d.maximum), "%.4f",
                                      ImGuiSliderFlags_AlwaysClamp);
            value = number;
        }
        if (edited) {
            changed = adjustments_.Set(i, value) || changed;
        }
        ImGui::SameLine();
        ImGui::Text("%s (%s)", d.label.c_str(), d.unit.c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s.%s\n%.4g ... %.4g", d.group.c_str(), d.key.c_str(), d.minimum, d.maximum);
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (changed) {
        ApplyAdjustments();
    }
    ImGui::End();
}
#endif
