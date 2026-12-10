#pragma once
#include <array>
#include <cstddef>

namespace Engine {
namespace PostEffects {
// 1行が1エフェクト。生成するシェーダーと、描画時に必要な入力を対応させる。
struct Definition {
    const char *name;
    const wchar_t *shader;
    unsigned int constantSlot; // 0は追加定数なし。1〜5はルートシグネチャの定数スロット。
    bool usesDepth;
};
inline constexpr std::array<Definition, 13> kCatalog{{
    {"Normal", L"Resources/shaders/hlsl/CopyImage.PS.hlsl", 0, false},
    {"Grayscale", L"Resources/shaders/hlsl/Grayscale.PS.hlsl", 0, false},
    {"Sepia", L"Resources/shaders/hlsl/Sepia.PS.hlsl", 0, false},
    {"Vignetting", L"Resources/shaders/hlsl/Vignette.PS.hlsl", 1, false},
    {"BoxFilter 3x3", L"Resources/shaders/hlsl/BoxFilter3x3.PS.hlsl", 0, false},
    {"BoxFilter 5x5", L"Resources/shaders/hlsl/BoxFilter5x5.PS.hlsl", 0, false},
    {"GaussianFilter / Smoothing", L"Resources/shaders/hlsl/GaussianFilter.PS.hlsl", 0, false},
    {"LuminanceBasedOutline", L"Resources/shaders/hlsl/LuminanceBasedOutline.PS.hlsl", 0, false},
    {"DepthBasedOutline", L"Resources/shaders/hlsl/DepthBasedOutline.PS.hlsl", 2, true},
    {"RadialBlur", L"Resources/shaders/hlsl/RadialBlur.PS.hlsl", 3, false},
    {"Dissolve", L"Resources/shaders/hlsl/Dissolve.PS.hlsl", 4, false},
    {"Random", L"Resources/shaders/hlsl/Random.PS.hlsl", 5, false},
    {"Bloom", L"Resources/shaders/hlsl/Bloom.PS.hlsl", 0, false},
}};

// 追加する定数スロットを誤記した場合、GPUへ送る前にコンパイルで検出する。
constexpr bool ValidBindings() {
    for (const auto &effect : kCatalog) {
        if (effect.constantSlot >= 6) {
            return false;
        }
    }
    return true;
}
static_assert(ValidBindings());

// 外部入力が不正でも、従来と同じ通常コピーへ戻す。
constexpr size_t Index(int mode) {
    return mode >= 0 && static_cast<size_t>(mode) < kCatalog.size() ? static_cast<size_t>(mode) : 0;
}
constexpr const Definition &Get(int mode) {
    return kCatalog[Index(mode)];
}
} // namespace PostEffects

} // namespace Engine
