#pragma once
#include <algorithm>
#include <cmath>

// エディタのパネルと3D描画で、同じ余白・表示領域を使う。
struct EditorWorkspaceLayout {
    float leftPanelWidth, rightPanelWidth, toolbarHeight, bottomPanelHeight;
    float viewportX, viewportY, viewportWidth, viewportHeight, sidePanelHeight;
    // 画面の縦横比とステージの奥行きを考慮し、全体が収まる距離を求める。
    float FrameDistance(float width, float height, float depth) const {
        constexpr float kPitch = .65f, kFieldOfView = .65f;
        const float tangent = std::tan(kFieldOfView * .5f);
        const float halfHeight = height * .5f, halfDepth = depth * .5f;
        const float horizontal = width * .5f / (tangent * viewportWidth / viewportHeight);
        const float vertical = (halfHeight * std::cos(kPitch) + halfDepth * std::sin(kPitch)) / tangent;
        const float nearDepth = halfHeight * std::sin(kPitch) + halfDepth * std::cos(kPitch);
        return (std::max)(28.f, ((std::max)(horizontal, vertical) + nearDepth + 3.f) * 1.08f);
    }
    // 保存・配置のパネルを残したまま、中央をできるだけ広く使う。
    static EditorWorkspaceLayout Make(float width, float height, bool stageEditor) {
        const float left = std::clamp(width * (stageEditor ? .18f : .15f), stageEditor ? 248.f : 240.f, 300.f);
        const float right = std::clamp(width * (stageEditor ? .22f : .20f), stageEditor ? 320.f : 340.f, 400.f);
        const float top = stageEditor ? 48.f : 38.f;
        const float bottom = stageEditor      ? 132.f
                             : height < 820.f ? std::clamp(height * .28f, 220.f, 320.f)
                                              : std::clamp(height * .32f, 280.f, 420.f);
        return {left,
                right,
                top,
                bottom,
                left,
                top,
                (std::max)(1.f, width - left - right),
                (std::max)(1.f, height - top - bottom),
                (std::max)(1.f, height - top)};
    }
};
