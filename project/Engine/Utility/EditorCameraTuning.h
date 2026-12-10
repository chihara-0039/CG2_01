#pragma once

namespace Engine {
// 編集カメラの操作感。エンジンは保存方法に依存せず、検証済みの設定値を受け取る。
struct EditorCameraTuning {
    float wheelZoom = .01f;
    float padOrbit = .035f;
    float padPan = .08f;
    float padZoom = .12f;
    float mouseOrbit = .005f;
    float mousePan = .02f;
    float minimumDistance = 1.f;
};

} // namespace Engine
