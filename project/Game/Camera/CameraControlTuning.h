#pragma once
// 外部ファイルがない場合も、従来と同じ動作を保つ初期値。
struct CameraControlTuning {
    float mouseSpeed = 0.004f; // マウス感度（rad/pixel）
    float keySpeed = 0.025f; // 矢印キー・画面端の回転速度（rad/frame）
    float stickSpeed = 0.045f; // スティック回転速度（rad/frame）
    float keyboardZoom = 0.008f; // Q/Eズーム速度（rad/frame）
    float triggerZoom = 0.018f; // トリガーズーム速度（rad/frame）
    float targetHeight = 0.8f; // 注視点の高さ（m）
};
