#include "HitEffectEditorView.h"

#include <cstring>

#include "Camera.h"
#include "externals/imgui/imgui.h"

namespace {
void CopyPresetName(std::array<char, 64> &buffer, const std::string &name) {
    buffer.fill('\0');
    strncpy_s(buffer.data(), buffer.size(), name.c_str(), _TRUNCATE);
}
}

// 衝撃エフェクトの各パラメーターと保存・読み込み操作をGUIへ表示する。
void HitEffectEditorView::Draw(Context &context) {
    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "[ Effect Editor ]");
    int effectType = context.stormMode ? 1 : 0;
    const char *effectTypes[] = {"Hit Effect", "Tempest Storm"};
    if (ImGui::Combo("Effect Type", &effectType, effectTypes, IM_ARRAYSIZE(effectTypes))) {
        context.stormMode = effectType == 1;
        if (context.particles) {
            context.particles->SetStormActive(false);
            context.particles->ClearParticles();
            if (context.stormMode) {
                context.particles->SetStormActive(true, {context.previewPosition.x, 0.0f, context.previewPosition.z});
            }
        }
    }
    if (context.stormMode) {
        ImGui::TextColored(ImVec4(0.52f, 0.72f, 1.0f, 1.0f), "Persistent preview: clouds / wind / rain / lightning");
        context.drawStormEditor();
        return;
    }
    ImGui::Text("SPACE / H : Trigger");
    ImGui::Checkbox("Auto Trigger", &context.autoPlay);
    ImGui::Checkbox("Show GPU Sphere", &context.showGpuSphere);
    ImGui::SliderFloat("Interval", &context.interval, 0.2f, 3.0f);

    if (ImGui::Button(context.stormMode ? "Restart Tempest Storm" : "Trigger Saber Hit", ImVec2(-1, 24)) &&
        context.particles) {
        if (context.stormMode) {
            context.particles->SetStormActive(false);
            context.particles->ClearParticles();
            context.particles->SetStormActive(true, {context.previewPosition.x, 0.0f, context.previewPosition.z});
        } else {
            context.emitPreviewBurst();
        }
    }
    if (ImGui::Button("Clear Particles", ImVec2(-1, 24)) && context.particles) {
        context.particles->ClearParticles();
    }

    DrawCoreShape(context);

    DrawDetail(context);

    DrawColors(context);

    DrawRandomization(context);

    DrawPresets(context);

    DrawSavedPresets(context);

    DrawSpawn(context);
}

// 大きさ・寿命・輪郭の形を調整する。
void HitEffectEditorView::DrawCoreShape(Context &context) {
    if (ImGui::CollapsingHeader("Core Shape", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Size", &context.settings.size, 0.2f, 3.0f);
        ImGui::SliderFloat("Brightness", &context.settings.brightness, 0.1f, 2.5f);
        ImGui::SliderFloat("Life Scale", &context.settings.lifeScale, 0.2f, 3.0f);
        ImGui::SliderFloat("Slash Angle", &context.settings.slashAngle, -3.14f, 3.14f);
        ImGui::SliderFloat("Slash Spread", &context.settings.slashSpread, 0.2f, 3.14f);
        ImGui::Checkbox("Mirror Slash", &context.mirrorSlash);
        ImGui::SliderInt("Burst Count", &context.burstCount, 1, 8);
        ImGui::SliderFloat("Burst Radius", &context.burstRadius, 0.0f, 2.0f);
    }
}

// 発生数・速度・雷の枝分かれを調整する。
void HitEffectEditorView::DrawDetail(Context &context) {
    if (ImGui::CollapsingHeader("Detail", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderInt("Slash Count", &context.settings.slashCount, 1, 32);
        ImGui::SliderInt("Spark Count", &context.settings.sparkCount, 0, 160);
        ImGui::SliderFloat("Spark Speed", &context.settings.sparkSpeed, 0.1f, 3.0f);
        ImGui::SliderFloat("Spark Length", &context.settings.sparkLength, 0.1f, 3.0f);
        ImGui::SliderFloat("Scatter Radius", &context.settings.scatterRadius, 0.0f, 3.0f);
        ImGui::SliderFloat("Blue Ratio", &context.settings.blueRatio, 0.0f, 1.0f);
        ImGui::SliderFloat("Ring Power", &context.settings.ringPower, 0.0f, 3.0f);
        ImGui::SliderFloat("Core Power", &context.settings.corePower, 0.0f, 3.0f);
        ImGui::SliderFloat("Cross Power", &context.settings.crossPower, 0.0f, 3.0f);
        ImGui::SliderFloat("Pillar Power", &context.settings.pillarPower, 0.0f, 3.0f);
        ImGui::SliderInt("Main Bolt Count", &context.settings.lightningCount, 0, 12);
        ImGui::SliderInt("Lightning Segments", &context.settings.lightningSegments, 2, 8);
        ImGui::SliderFloat("Lightning Length", &context.settings.lightningLength, 0.1f, 4.0f);
        ImGui::SliderFloat("Lightning Spread", &context.settings.lightningSpread, 0.0f, 3.0f);
        ImGui::SliderFloat("Lightning Power", &context.settings.lightningPower, 0.0f, 3.0f);
        ImGui::SliderFloat("Main Bolt Width", &context.settings.lightningWidth, 0.1f, 4.0f);
        ImGui::SliderFloat("Glow Width", &context.settings.lightningGlowWidth, 1.0f, 8.0f);
        ImGui::SliderFloat("Glow Opacity", &context.settings.lightningGlowOpacity, 0.0f, 1.0f);
        ImGui::SliderInt("Branch Count", &context.settings.lightningBranchCount, 0, 12);
        ImGui::SliderFloat("Branch Length", &context.settings.lightningBranchLength, 0.05f, 1.0f);
        ImGui::SliderFloat("Branch Spread", &context.settings.lightningBranchSpread, 0.0f, 1.57f);
        ImGui::SliderFloat("Branch Width", &context.settings.lightningBranchWidth, 0.1f, 1.0f);
        const char *lightningModes[] = {"Radial", "Slash Forward", "Slash Axis", "Custom"};
        ImGui::Combo("Lightning Mode", &context.settings.lightningMode, lightningModes, 4);
        if (context.settings.lightningMode == 3) {
            ImGui::SliderFloat("Lightning Direction", &context.settings.lightningDirection, -3.14f, 3.14f);
        }
        if (context.settings.lightningMode != 0) {
            ImGui::SliderFloat("Direction Spread", &context.settings.lightningDirectionSpread, 0.0f, 1.57f);
        }
    }
}

// 構成要素ごとの色を調整する。
void HitEffectEditorView::DrawColors(Context &context) {
    if (ImGui::CollapsingHeader("Colors", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::ColorEdit4("Core Color", &context.settings.coreColor.x);
        ImGui::ColorEdit4("Slash Color", &context.settings.slashColor.x);
        ImGui::ColorEdit4("Spark Primary", &context.settings.sparkColor.x);
        ImGui::ColorEdit4("Spark Secondary", &context.settings.sparkSecondaryColor.x);
        ImGui::ColorEdit4("Ring Color", &context.settings.ringColor.x);
        ImGui::ColorEdit4("Cross Color", &context.settings.crossColor.x);
        ImGui::ColorEdit4("Pillar Color", &context.settings.pillarColor.x);
        ImGui::ColorEdit4("Lightning Color", &context.settings.lightningColor.x);
        ImGui::ColorEdit4("Lightning Glow", &context.settings.lightningGlowColor.x);
    }
}

// 位置・向き・寿命などのばらつきを調整する。
void HitEffectEditorView::DrawRandomization(Context &context) {
    if (ImGui::CollapsingHeader("Randomization", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Random Position", &context.settings.randomizePosition);
        ImGui::Checkbox("Random Direction", &context.settings.randomizeDirection);
        ImGui::Checkbox("Random Angle", &context.settings.randomizeAngle);
        if (context.settings.randomizeAngle) {
            ImGui::SliderFloat("Angle Random Range", &context.settings.angleRandomRange, 0.0f, 3.14f);
        }
        ImGui::Checkbox("Random Scale", &context.settings.randomizeScale);
        ImGui::Checkbox("Random Lifetime", &context.settings.randomizeLifetime);
        ImGui::Checkbox("Random Color", &context.settings.randomizeColor);
    }
}

// 用途に応じた初期設定を選ぶ。
void HitEffectEditorView::DrawPresets(Context &context) {
    if (ImGui::CollapsingHeader("Presets", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Button("Saber Impact", ImVec2(140, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 1.25f;
            context.settings.brightness = 1.55f;
            context.settings.slashCount = 18;
            context.settings.sparkCount = 84;
            context.settings.ringPower = 1.35f;
            context.settings.corePower = 1.15f;
            context.settings.crossPower = 1.3f;
            context.settings.pillarPower = 0.8f;
            context.burstCount = 2;
            context.burstRadius = 0.18f;
        }
        ImGui::SameLine();
        if (ImGui::Button("Blue Flash", ImVec2(120, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.brightness = 1.9f;
            context.settings.lifeScale = 0.85f;
            context.settings.slashSpread = 2.2f;
            context.settings.sparkCount = 112;
            context.settings.blueRatio = 0.95f;
            context.settings.corePower = 1.6f;
            context.settings.crossPower = 1.8f;
            context.settings.pillarPower = 1.2f;
            context.settings.slashColor = {0.42f, 0.78f, 1.0f, 1.0f};
            context.settings.sparkColor = {0.42f, 0.78f, 1.0f, 1.0f};
            context.settings.crossColor = {0.55f, 0.82f, 1.0f, 1.0f};
            context.burstCount = 1;
            context.burstRadius = 0.0f;
        }
        if (ImGui::Button("Spark Burst", ImVec2(140, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 0.9f;
            context.settings.brightness = 1.35f;
            context.settings.lifeScale = 1.45f;
            context.settings.slashCount = 7;
            context.settings.sparkCount = 150;
            context.settings.sparkSpeed = 2.15f;
            context.settings.sparkLength = 1.6f;
            context.settings.scatterRadius = 1.6f;
            context.settings.blueRatio = 0.25f;
            context.settings.ringPower = 0.65f;
            context.settings.corePower = 0.8f;
            context.settings.crossPower = 0.55f;
            context.settings.pillarPower = 0.2f;
            context.burstCount = 3;
            context.burstRadius = 0.35f;
        }
        ImGui::SameLine();
        if (ImGui::Button("Heavy Hit", ImVec2(120, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 1.85f;
            context.settings.brightness = 1.25f;
            context.settings.lifeScale = 2.0f;
            context.settings.slashSpread = 1.05f;
            context.settings.slashCount = 13;
            context.settings.sparkCount = 44;
            context.settings.ringPower = 2.2f;
            context.settings.corePower = 1.35f;
            context.settings.crossPower = 0.85f;
            context.settings.pillarPower = 1.65f;
            context.burstCount = 1;
            context.burstRadius = 0.0f;
        }
        if (ImGui::Button("Cinematic Finisher", ImVec2(-1, 28))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 2.15f;
            context.settings.brightness = 2.15f;
            context.settings.lifeScale = 1.55f;
            context.settings.slashAngle = -0.42f;
            context.settings.slashSpread = 2.75f;
            context.settings.slashCount = 30;
            context.settings.sparkCount = 160;
            context.settings.sparkSpeed = 2.45f;
            context.settings.sparkLength = 2.2f;
            context.settings.scatterRadius = 1.35f;
            context.settings.blueRatio = 0.72f;
            context.settings.ringPower = 2.8f;
            context.settings.corePower = 2.25f;
            context.settings.crossPower = 2.65f;
            context.settings.pillarPower = 1.45f;
            context.settings.slashColor = {0.38f, 0.78f, 1.0f, 1.0f};
            context.settings.sparkColor = {0.38f, 0.78f, 1.0f, 1.0f};
            context.settings.sparkSecondaryColor = {1.0f, 0.48f, 0.10f, 1.0f};
            context.settings.ringColor = {0.38f, 0.78f, 1.0f, 1.0f};
            context.mirrorSlash = false;
            context.burstCount = 4;
            context.burstRadius = 0.28f;
            context.emitPreviewBurst();
        }
        if (ImGui::Button("Lightning Slash", ImVec2(-1, 28))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 1.55f;
            context.settings.brightness = 2.05f;
            context.settings.lifeScale = 0.95f;
            context.settings.slashAngle = -0.28f;
            context.settings.slashSpread = 0.55f;
            context.settings.slashCount = 1;
            context.settings.sparkCount = 92;
            context.settings.sparkSpeed = 1.85f;
            context.settings.sparkLength = 1.75f;
            context.settings.scatterRadius = 1.05f;
            context.settings.blueRatio = 0.88f;
            context.settings.ringPower = 1.25f;
            context.settings.corePower = 1.55f;
            context.settings.crossPower = 1.35f;
            context.settings.pillarPower = 0.45f;
            context.settings.lightningCount = 3;
            context.settings.lightningSegments = 5;
            context.settings.lightningLength = 2.15f;
            context.settings.lightningSpread = 1.55f;
            context.settings.lightningPower = 1.55f;
            context.settings.lightningWidth = 2.2f;
            context.settings.lightningGlowWidth = 3.6f;
            context.settings.lightningGlowOpacity = 0.28f;
            context.settings.lightningBranchCount = 4;
            context.settings.lightningBranchLength = 0.38f;
            context.settings.lightningBranchSpread = 0.72f;
            context.settings.lightningBranchWidth = 0.38f;
            context.settings.lightningMode = 2;
            context.settings.lightningDirectionSpread = 0.28f;
            context.settings.lightningColor = {0.40f, 0.86f, 1.0f, 1.0f};
            context.settings.lightningGlowColor = {0.24f, 0.28f, 1.0f, 1.0f};
            context.settings.sparkColor = {0.40f, 0.86f, 1.0f, 1.0f};
            context.settings.sparkSecondaryColor = {1.0f, 0.86f, 0.40f, 1.0f};
            context.mirrorSlash = false;
            context.burstCount = 2;
            context.burstRadius = 0.16f;
            context.emitPreviewBurst();
        }
        if (ImGui::Button("Shock Ring", ImVec2(140, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 1.35f;
            context.settings.brightness = 1.75f;
            context.settings.lifeScale = 1.35f;
            context.settings.slashCount = 1;
            context.settings.slashSpread = 0.2f;
            context.settings.sparkCount = 32;
            context.settings.sparkSpeed = 0.75f;
            context.settings.sparkLength = 0.9f;
            context.settings.scatterRadius = 0.45f;
            context.settings.ringPower = 3.0f;
            context.settings.corePower = 1.25f;
            context.settings.crossPower = 0.15f;
            context.settings.pillarPower = 0.15f;
            context.settings.lightningCount = 6;
            context.settings.lightningSegments = 6;
            context.settings.lightningLength = 0.8f;
            context.settings.lightningSpread = 2.4f;
            context.settings.lightningPower = 0.75f;
            context.settings.lightningMode = 0;
            context.settings.lightningColor = {0.52f, 0.92f, 1.0f, 1.0f};
            context.settings.ringColor = {0.52f, 0.92f, 1.0f, 1.0f};
            context.burstCount = 1;
            context.burstRadius = 0.0f;
            context.emitPreviewBurst();
        }
        ImGui::SameLine();
        if (ImGui::Button("Thin Cut", ImVec2(120, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.settings.size = 1.2f;
            context.settings.brightness = 2.2f;
            context.settings.lifeScale = 0.62f;
            context.settings.slashAngle = -0.64f;
            context.settings.slashSpread = 0.2f;
            context.settings.slashCount = 1;
            context.settings.sparkCount = 24;
            context.settings.sparkSpeed = 1.25f;
            context.settings.sparkLength = 1.25f;
            context.settings.scatterRadius = 0.25f;
            context.settings.blueRatio = 1.0f;
            context.settings.ringPower = 0.35f;
            context.settings.corePower = 0.75f;
            context.settings.crossPower = 0.25f;
            context.settings.pillarPower = 0.0f;
            context.settings.lightningCount = 2;
            context.settings.lightningSegments = 3;
            context.settings.lightningLength = 1.15f;
            context.settings.lightningSpread = 0.55f;
            context.settings.lightningPower = 0.55f;
            context.settings.lightningMode = 1;
            context.settings.lightningDirectionSpread = 0.12f;
            context.burstCount = 1;
            context.burstRadius = 0.0f;
            context.emitPreviewBurst();
        }
    }
}

// 名前付き設定の一覧と保存・読込を表示する。
void HitEffectEditorView::DrawSavedPresets(Context &context) {
    if (ImGui::CollapsingHeader("Saved Presets", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Include in Showcase", &context.includeInShowcase);
        ImGui::InputText("Preset Name", context.presetNameBuffer.data(), context.presetNameBuffer.size());
        if (ImGui::Button("Save Preset", ImVec2(135, 24))) {
            context.savePreset(context.presetNameBuffer.data());
        }
        ImGui::SameLine();
        if (ImGui::Button("Refresh", ImVec2(100, 24))) {
            context.reloadPresetNames();
        }

        const char *selectedPresetName =
            context.selectedPresetIndex >= 0 &&
                    context.selectedPresetIndex < static_cast<int>(context.presetNames.size())
                ? context.presetNames[context.selectedPresetIndex].c_str()
                : "Select saved preset";
        if (ImGui::BeginCombo("Saved", selectedPresetName)) {
            for (int i = 0; i < static_cast<int>(context.presetNames.size()); ++i) {
                bool selected = context.selectedPresetIndex == i;
                if (ImGui::Selectable(context.presetNames[i].c_str(), selected)) {
                    context.selectedPresetIndex = i;
                    CopyPresetName(context.presetNameBuffer, context.presetNames[i]);
                }
                if (selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Load Selected", ImVec2(135, 24))) {
            if (context.selectedPresetIndex >= 0 &&
                context.selectedPresetIndex < static_cast<int>(context.presetNames.size())) {
                context.loadPreset(context.presetNames[context.selectedPresetIndex]);
            } else {
                context.status = "Preset: nothing selected";
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Save Over", ImVec2(100, 24))) {
            if (context.selectedPresetIndex >= 0 &&
                context.selectedPresetIndex < static_cast<int>(context.presetNames.size())) {
                context.savePreset(context.presetNames[context.selectedPresetIndex]);
            } else {
                context.savePreset(context.presetNameBuffer.data());
            }
        }
        ImGui::TextWrapped("%s", context.status.c_str());
    }
}

// 発生位置と確認用のカメラを調整する。
void HitEffectEditorView::DrawSpawn(Context &context) {
    if (ImGui::CollapsingHeader("Spawn", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::DragFloat3("Position", &context.previewPosition.x, 0.05f, -20.0f, 20.0f);
        if (ImGui::Button("Focus Camera", ImVec2(-1, 24))) {
            context.camera->ForceReset(context.previewPosition, 4.0f, {0.25f, 0.0f, 0.0f});
        }
        if (ImGui::Button("Reset Tuning", ImVec2(-1, 24))) {
            context.settings = Engine::ParticleManager::HitEffectSettings{};
            context.mirrorSlash = false;
            context.burstCount = 1;
            context.burstRadius = 0.0f;
        }
    }
}
