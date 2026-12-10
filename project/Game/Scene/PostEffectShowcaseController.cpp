#include "PostEffectShowcaseController.h"
#include "MathConstants.h"

#include "Input.h"
#include "ParticleManager.h"
#include "PostProcessRenderer.h"
#include "externals/imgui/imgui.h"
#include <algorithm>
#include <iterator>

namespace {
/// 入力キー、PostProcess内部番号、画面表示名の対応表。
struct PostEffectBinding {
    BYTE key;
    int mode;
    const char *keyLabel;
};

constexpr PostEffectBinding kBindings[] = {
    {DIK_1, 1, "1"},
    {DIK_2, 3, "2"},
    {DIK_3, 6, "3"},
    {DIK_4, 4, "4"},
    {DIK_5, 5, "5"},
    {DIK_6, 7, "6"},
    {DIK_7, 8, "7"},
    {DIK_8, 9, "8"},
    {DIK_9, 10, "9"},
    {DIK_0, 11, "0"},
};

// ポストエフェクトの番号を、画面に表示する名前へ変換する。
const char *GetEffectName(int mode) {
    return Engine::PostEffects::Get(mode).name;
}

} // namespace

void PostEffectShowcaseController::Reset(Engine::PostProcessRenderer &postProcess) {
    ReturnToNormal(postProcess);
}

// 表示する画面効果を切り替え、ディゾルブなどの時間変化を進める。
bool PostEffectShowcaseController::Update(Engine::Input &input, Engine::ParticleManager *particleManager,
                                          Engine::PostProcessRenderer &postProcess) {
    postProcess.SetEnabled(true);

    // 画面空間エフェクトを評価しやすくするため、パーティクル演出を停止する。
    if (particleManager) {
        particleManager->SetStormActive(false);
        particleManager->SetDrawGPUParticleSphere(false);
        particleManager->ClearParticles();
    }

    if (input.TriggerKey(DIK_N)) {
        ReturnToNormal(postProcess);
    }
    for (const PostEffectBinding &binding : kBindings) {
        if (!input.TriggerKey(binding.key)) {
            continue;
        }
        if (binding.mode == 10) {
            StartDissolve(postProcess);
        } else if (binding.mode == 11) {
            dissolvePlaying_ = false;
            returnToNormalNextFrame_ = false;
            postProcess.SetPostEffectMode(binding.mode);
            postProcess.SetRandomMode(0);
            postProcess.SetRandomStrength(0.55f);
        } else {
            dissolvePlaying_ = false;
            returnToNormalNextFrame_ = false;
            postProcess.SetPostEffectMode(binding.mode);
        }
    }
    UpdateDissolve(postProcess);
    return input.TriggerKey(DIK_TAB);
}

// 通常プレイ中に使うポストエフェクトの切り替え入力を処理する。
void PostEffectShowcaseController::UpdateGameplay(Engine::Input &input, Engine::PostProcessRenderer &postProcess) {
    postProcess.SetEnabled(true);
    if (input.TriggerKey(DIK_N)) {
        ReturnToNormal(postProcess);
    }
    for (const PostEffectBinding &binding : kBindings) {
        if (!input.TriggerKey(binding.key)) {
            continue;
        }
        if (binding.mode == 10) {
            StartDissolve(postProcess);
        } else if (binding.mode == 11) {
            dissolvePlaying_ = false;
            returnToNormalNextFrame_ = false;
            postProcess.SetPostEffectMode(binding.mode);
            postProcess.SetRandomMode(0);
            postProcess.SetRandomStrength(0.55f);
        } else {
            dissolvePlaying_ = false;
            returnToNormalNextFrame_ = false;
            postProcess.SetPostEffectMode(binding.mode);
        }
    }
    UpdateDissolve(postProcess);
}

// ディゾルブの開始値と経過時間を設定し、画面遷移を始める。
void PostEffectShowcaseController::StartDissolve(Engine::PostProcessRenderer &postProcess) {
    dissolvePlaying_ = true;
    returnToNormalNextFrame_ = false;
    dissolveThreshold_ = 0.0f;
    postProcess.SetDissolveThreshold(0.0f);
    postProcess.SetPostEffectMode(10);
}

// 経過時間に合わせて、ディゾルブのしきい値を進める。
void PostEffectShowcaseController::UpdateDissolve(Engine::PostProcessRenderer &postProcess) {
    if (returnToNormalNextFrame_) {
        ReturnToNormal(postProcess);
        return;
    }
    if (!dissolvePlaying_) {
        return;
    }
    dissolveThreshold_ += (Engine::SimulationTime::kFixedDeltaSeconds) / kDissolveDurationSeconds;
    if (dissolveThreshold_ >= 1.0f) {
        // threshold=1の完全消去フレームを描画してから、次フレームで通常へ戻す。
        dissolvePlaying_ = false;
        dissolveThreshold_ = 1.0f;
        returnToNormalNextFrame_ = true;
        postProcess.SetDissolveThreshold(1.0f);
        return;
    }
    postProcess.SetDissolveThreshold(dissolveThreshold_);
}

// 一時的な画面効果を解除し、通常の描画設定へ戻す。
void PostEffectShowcaseController::ReturnToNormal(Engine::PostProcessRenderer &postProcess) {
    dissolvePlaying_ = false;
    returnToNormalNextFrame_ = false;
    dissolveThreshold_ = 0.0f;
    postProcess.SetDissolveThreshold(0.0f);
    postProcess.SetPostEffectMode(0);
}

// 通常プレイのポストエフェクト設定を、デバッグGUIへ表示する。
void PostEffectShowcaseController::DrawGameplayImGui(const Engine::PostProcessRenderer &postProcess) const {
    const ImGuiIO &io = ImGui::GetIO();
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
                                        ImGuiWindowFlags_NoNav;
    constexpr float kWidth = 360.0f;
#ifdef NDEBUG
    const float sceneRight = io.DisplaySize.x;
    const float gameplayHeaderY = 18.0f;
#else
    // Inspectorの左端をシーンビュー右端として扱い、HUDをパネルの裏へ入れない。
    const float inspectorWidth = std::clamp(io.DisplaySize.x * 0.20f, 340.0f, 400.0f);
    const float sceneRight = io.DisplaySize.x - inspectorWidth;
    const float gameplayHeaderY = 56.0f;
#endif
    ImGui::SetNextWindowPos(ImVec2(sceneRight - kWidth - 18.0f, gameplayHeaderY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kWidth, 74.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.68f);
    ImGui::Begin("CG5 Gameplay PostEffect", nullptr, kFlags);
    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.36f, 1.0f), "CG5 PostEffect: %s",
                       GetEffectName(postProcess.GetPostEffectMode()));
    ImGui::TextUnformatted("N: Normal  1: Grayscale  9: Full Dissolve  2-0: Extra");
    ImGui::End();
}

// 画面効果の展示の設定と状態をGUIへ表示し、編集入力を反映する。
void PostEffectShowcaseController::DrawImGui(const Engine::PostProcessRenderer &postProcess) const {
    const ImGuiIO &io = ImGui::GetIO();
    constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
                                        ImGuiWindowFlags_NoNav;

#ifdef NDEBUG
    const float headerX = 24.0f;
    const float headerWidth = io.DisplaySize.x - 48.0f;
    const float headerY = 20.0f;
#else
    const float hierarchyWidth = std::clamp(io.DisplaySize.x * 0.15f, 240.0f, 300.0f);
    const float inspectorWidth = std::clamp(io.DisplaySize.x * 0.20f, 340.0f, 400.0f);
    const float headerX = hierarchyWidth + 24.0f;
    const float headerWidth = io.DisplaySize.x - hierarchyWidth - inspectorWidth - 48.0f;
    const float headerY = 58.0f;
#endif

    ImGui::SetNextWindowPos(ImVec2(headerX, headerY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(headerWidth, 92.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("PostEffect Showcase Header", nullptr, kFlags);
    ImGui::SetWindowFontScale(1.45f);
    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.36f, 1.0f), "POST EFFECT SHOWCASE");
    ImGui::SetWindowFontScale(1.15f);
    ImGui::Text("Current : %s", GetEffectName(postProcess.GetPostEffectMode()));
    ImGui::TextUnformatted("N: Normal / 9: Full Dissolve / 1-0: PostEffects");
    ImGui::End();

#ifdef NDEBUG
    const float margin = 24.0f;
    const float height = 214.0f;
    ImGui::SetNextWindowPos(ImVec2(margin, io.DisplaySize.y - height - margin), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x - margin * 2.0f, height), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("PostEffect Showcase Controls", nullptr, kFlags);
    ImGui::TextColored(ImVec4(1.0f, 0.82f, 0.36f, 1.0f), "PostEffect Controls");
    ImGui::Separator();
    ImGui::TextUnformatted("Particle effects are disabled so each screen-space effect is easy to inspect.");
    ImGui::Columns(2, "PostEffectOnlyKeyColumns", false);
    for (int i = 0; i < static_cast<int>(std::size(kBindings)); ++i) {
        ImGui::Text("%s : %s", kBindings[i].keyLabel, GetEffectName(kBindings[i].mode));
        if (i == 4) {
            ImGui::NextColumn();
        }
    }
    ImGui::Columns(1);
    ImGui::TextUnformatted("TAB : Back to Stage Select     MMB : Orbit     Shift+MMB : Pan     Wheel : Zoom");
    ImGui::End();
#endif
}
