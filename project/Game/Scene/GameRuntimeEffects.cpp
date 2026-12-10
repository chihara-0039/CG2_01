// プリセット保存、エフェクト再生、評価課題用ショーケースを管理する。
#include "MathConstants.h"
#include "GameRuntime.h"
#include "EffectPresetStore.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <random>
#include "externals/imgui/imgui.h"

namespace {
constexpr const char *kEffectPresetPath = "Resources/presets/effect_presets.json";
constexpr const char *kStormPresetPath = "Resources/presets/storm_effect_presets.json";
constexpr const char *kStormShowcaseName = "Tempest Storm";

// ImGuiの固定長入力欄へ、終端を保証してプリセット名を反映する。
void CopyPresetName(std::array<char, 64> &buffer, const std::string &name) {
    buffer.fill('\0');
    strncpy_s(buffer.data(), buffer.size(), name.c_str(), _TRUNCATE);
}
} // namespace

void GameRuntime::LoadStormPresetNames() {
    const EffectPresetStore store;
    const auto result = store.LoadStormPresetNames(kStormPresetPath, kStormShowcaseName);
    stormPresetNames_ = result.all;
    stormShowcasePresetNames_ = result.showcase;
    stormPresetSelectedIndex_ = -1;
    if (!result.status.empty()) {
        stormPresetStatus_ = result.status;
    }
}

// 嵐の設定を、名前付きプリセットとして保存する。
bool GameRuntime::SaveStormPreset(const std::string &name) {
    if (name.empty() || !particleManager_) {
        stormPresetStatus_ = "Storm preset: invalid name";
        return false;
    }

    EffectPresetStore::StormPreset preset;
    preset.settings = particleManager_->GetStormSettings();
    preset.includeInShowcase = stormPresetIncludeInShowcase_;

    const EffectPresetStore store;
    if (!store.SaveStormPreset(kStormPresetPath, name, preset, stormPresetStatus_)) {
        return false;
    }

    LoadEffectPresetNames();
    for (int i = 0; i < static_cast<int>(stormPresetNames_.size()); ++i) {
        if (stormPresetNames_[i] == name) {
            stormPresetSelectedIndex_ = i;
            break;
        }
    }
    CopyPresetName(stormPresetNameBuffer_, name);
    return true;
}

// 指定した嵐の設定を読み、各パラメーターへ反映する。
bool GameRuntime::LoadStormPreset(const std::string &name) {
    if (!particleManager_) {
        return false;
    }

    EffectPresetStore::StormPreset preset;
    preset.settings = particleManager_->GetStormSettings();
    preset.includeInShowcase = stormPresetIncludeInShowcase_;

    const EffectPresetStore store;
    if (!store.LoadStormPreset(kStormPresetPath, kStormShowcaseName, name, preset, stormPresetStatus_)) {
        return false;
    }

    particleManager_->SetStormSettings(preset.settings);
    stormPresetIncludeInShowcase_ = preset.includeInShowcase;
    CopyPresetName(stormPresetNameBuffer_, name);
    return true;
}

// 保存済みエフェクトの名前を読み、エディタの選択肢を更新する。
void GameRuntime::LoadEffectPresetNames() {
    LoadStormPresetNames();

    const EffectPresetStore store;
    const auto result = store.LoadHitPresetNames(kEffectPresetPath);
    effectPresetNames_ = result.all;
    std::vector<std::string> showcasePresets = stormShowcasePresetNames_;
    showcasePresets.insert(showcasePresets.end(), result.showcase.begin(), result.showcase.end());
    effectShowcaseController_.SetPresets(std::move(showcasePresets), stormPresetNames_);
    effectPresetSelectedIndex_ = -1;
    effectPresetStatus_ = result.status;
}

// 現在のエフェクトを、種類に合うプリセットとして保存する。
bool GameRuntime::SaveEffectPreset(const std::string &name) {
    EffectPresetStore::HitPreset preset;
    preset.settings = effectPreviewHitSettings_;
    preset.showGpuSphere = effectPreviewShowGPUParticleSphere_;
    preset.mirrorSlash = effectPreviewMirrorSlash_;
    preset.burstCount = effectPreviewBurstCount_;
    preset.burstRadius = effectPreviewBurstRadius_;
    preset.includeInShowcase = effectPresetIncludeInShowcase_;

    const EffectPresetStore store;
    if (!store.SaveHitPreset(kEffectPresetPath, name, preset, effectPresetStatus_)) {
        return false;
    }

    LoadEffectPresetNames();
    for (int i = 0; i < static_cast<int>(effectPresetNames_.size()); ++i) {
        if (effectPresetNames_[i] == name) {
            effectPresetSelectedIndex_ = i;
            break;
        }
    }
    return true;
}

// 選択したプリセットを読み、エフェクト確認用の設定へ反映する。
bool GameRuntime::LoadEffectPreset(const std::string &name) {
    EffectPresetStore::HitPreset preset;
    preset.settings = effectPreviewHitSettings_;
    preset.showGpuSphere = effectPreviewShowGPUParticleSphere_;
    preset.mirrorSlash = effectPreviewMirrorSlash_;
    preset.burstCount = effectPreviewBurstCount_;
    preset.burstRadius = effectPreviewBurstRadius_;
    preset.includeInShowcase = effectPresetIncludeInShowcase_;

    const EffectPresetStore store;
    if (!store.LoadHitPreset(kEffectPresetPath, name, preset, effectPresetStatus_)) {
        return false;
    }

    effectPreviewHitSettings_ = preset.settings;
    effectPreviewShowGPUParticleSphere_ = preset.showGpuSphere;
    effectPreviewMirrorSlash_ = preset.mirrorSlash;
    effectPreviewBurstCount_ = preset.burstCount;
    effectPreviewBurstRadius_ = preset.burstRadius;
    effectPresetIncludeInShowcase_ = preset.includeInShowcase;

    if (currentMode_ == AppMode::EffectPreview) {
        effectPreviewStormMode_ = false;
        if (particleManager_) {
            particleManager_->SetStormActive(false);
        }
    }

    CopyPresetName(effectPresetNameBuffer_, name);
    return true;
}

// 現在選択しているエフェクトが嵐か判定する。
bool GameRuntime::IsCurrentEffectStorm() const {
    if (currentMode_ == AppMode::EffectPreview) {
        return effectPreviewStormMode_;
    }
    return currentMode_ == AppMode::EffectShowcase && effectShowcaseController_.IsCurrentStorm();
}

// 現在の設定から、確認用のエフェクトを一度発生させる。
void GameRuntime::EmitEffectPreviewBurst() {
    if (!particleManager_) {
        return;
    }

    if (currentMode_ == AppMode::EffectPreview || currentMode_ == AppMode::EffectShowcase) {
        effectShowcaseController_.NotifyImpact();
    }

    Engine::ParticleManager::HitEffectSettings settings = effectPreviewHitSettings_;
    if (effectPreviewMirrorSlash_) {
        settings.slashAngle = -settings.slashAngle;
    }

    const int burstCount = effectPreviewBurstCount_ < 1 ? 1 : effectPreviewBurstCount_;
    constexpr float kPi = Engine::Math::kPi;
    static std::mt19937 randomEngine(std::random_device{}());
    for (int i = 0; i < burstCount; ++i) {
        Engine::Vector3 burstPosition = effectPreviewPosition_;
        if (burstCount > 1 && effectPreviewBurstRadius_ > 0.0f) {
            const float angle = (static_cast<float>(i) / static_cast<float>(burstCount)) * kPi * 2.0f;
            burstPosition.x += std::cos(angle) * effectPreviewBurstRadius_;
            burstPosition.y += std::sin(angle * 1.7f) * effectPreviewBurstRadius_ * 0.35f;
            burstPosition.z += std::sin(angle) * effectPreviewBurstRadius_;
        }

        Engine::ParticleManager::HitEffectSettings burstSettings = settings;
        if (burstSettings.randomizeAngle && burstSettings.angleRandomRange > 0.0f) {
            std::uniform_real_distribution<float> angleOffset(-burstSettings.angleRandomRange,
                                                              burstSettings.angleRandomRange);
            const float randomAngle = angleOffset(randomEngine);
            burstSettings.slashAngle += randomAngle;
            burstSettings.lightningDirection += randomAngle;
        }
        const float burstT = burstCount <= 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(burstCount - 1);
        burstSettings.size *= 1.0f - 0.12f * burstT;
        burstSettings.brightness *= 1.0f - 0.10f * burstT;
        burstSettings.slashAngle += (static_cast<float>(i) - static_cast<float>(burstCount - 1) * 0.5f) * 0.22f;
        burstSettings.slashSpread += 0.18f * burstT;
        burstSettings.sparkSpeed *= 1.0f + 0.20f * burstT;
        burstSettings.ringPower *= 1.0f + 0.18f * burstT;
        particleManager_->EmitHitEffect(burstPosition, burstSettings);
    }
}

// エフェクト確認中の入力・自動発生・表示状態を更新する。
void GameRuntime::UpdateEffectPreview() {
    debugFlags_.showParticles = true;
    if (particleManager_) {
        particleManager_->SetDrawGPUParticleSphere(effectPreviewStormMode_ ? false
                                                                           : effectPreviewShowGPUParticleSphere_);
        if (effectPreviewStormMode_ && !particleManager_->IsStormActive()) {
            particleManager_->SetStormActive(true, {effectPreviewPosition_.x, 0.0f, effectPreviewPosition_.z});
        } else if (!effectPreviewStormMode_ && particleManager_->IsStormActive()) {
            particleManager_->SetStormActive(false);
        }
    }

    if (input_->TriggerKey(DIK_SPACE) && particleManager_) {
        if (effectPreviewStormMode_) {
            particleManager_->SetStormActive(false);
            particleManager_->ClearParticles();
            particleManager_->SetStormActive(true, {effectPreviewPosition_.x, 0.0f, effectPreviewPosition_.z});
        } else {
            EmitEffectPreviewBurst();
        }
    }

    if (!effectPreviewStormMode_ && effectPreviewAutoPlay_ && particleManager_) {
        constexpr float kDeltaTime = Engine::SimulationTime::kFixedDeltaSeconds;
        effectPreviewTimer_ += kDeltaTime;
        if (effectPreviewTimer_ >= effectPreviewInterval_) {
            effectPreviewTimer_ = 0.0f;
            EmitEffectPreviewBurst();
        }
    } else {
        effectPreviewTimer_ = 0.0f;
    }
}

// プリセット展示の選択と再生を進める。
void GameRuntime::UpdateEffectShowcase() {
    debugFlags_.showParticles = true;
    debugFlags_.showSkybox = false;
    if (particleManager_) {
        particleManager_->SetDrawGPUParticleSphere(false);
    }

    const bool returnToStageSelect = effectShowcaseController_.Update(
        *input_, particleManager_.get(), effectPreviewPosition_,
        [this](const std::string &name) { LoadStormPreset(name); },
        [this](const std::string &name) { LoadEffectPreset(name); }, [this]() { EmitEffectPreviewBurst(); },
        [this]() { LoadEffectPresetNames(); });
    if (returnToStageSelect) {
        stageSelect_->Initialize(object3dCommon_.get(), input_.get());
        RequestSceneChange(SceneType::StageSelect);
    }
}
// ポストエフェクト展示の切り替えと時間変化を進める。
void GameRuntime::UpdatePostEffectShowcase() {
    EnsurePostProcessInitialized();
    EnsureTerrainInitialized();
    debugFlags_.showParticles = false;
    debugFlags_.showSkybox = false;

    if (postEffectShowcaseController_.Update(*input_, particleManager_.get(), postProcess_)) {
        stageSelect_->Initialize(object3dCommon_.get(), input_.get());
        RequestSceneChange(SceneType::StageSelect);
    }
}
void GameRuntime::DrawEffectShowcaseImGui() {
    effectShowcaseController_.DrawImGui();
}
void GameRuntime::DrawPostEffectShowcaseImGui() {
    postEffectShowcaseController_.DrawImGui(postProcess_);
}
