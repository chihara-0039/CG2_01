#pragma once
#include "Input.h"
#include <initializer_list>

// A separate Input instance drives CPU-only Player physics. Real device state is untouched.
class InputTestPlayback {
  public:
    // 実機の入力を変更せず、検証用マウスの移動とボタン状態を設定する。
    static void Mouse(Engine::Input &input, LONG x, LONG y, int button = -1) { input.ApplyPlaybackMouse(x, y, button); }
    // 前回入力を残し、検証用のキーとスティックを次のフレームの状態へ進める。
    static void Advance(Engine::Input &input, float x, float z, const std::initializer_list<BYTE> &keys = {}) {
        input.ApplyPlaybackFrame(x, z, keys);
    }
};
