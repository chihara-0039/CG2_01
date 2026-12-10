#pragma once
#include "Input.h"

namespace MenuNavigation {
// 縦横どちらの並びも、矢印・WASD・十字キーで循環選択する。
inline int Move(int selected, int count, const Engine::Input &input) {
    if (count <= 0) {
        return -1;
    }
    const bool previous = input.TriggerKey(DIK_UP) || input.TriggerKey(DIK_LEFT) || input.TriggerKey(DIK_W) ||
                          input.TriggerKey(DIK_A) || input.TriggerControllerButton(XINPUT_GAMEPAD_DPAD_UP) ||
                          input.TriggerControllerButton(XINPUT_GAMEPAD_DPAD_LEFT);
    const bool next = input.TriggerKey(DIK_DOWN) || input.TriggerKey(DIK_RIGHT) || input.TriggerKey(DIK_S) ||
                      input.TriggerKey(DIK_D) || input.TriggerControllerButton(XINPUT_GAMEPAD_DPAD_DOWN) ||
                      input.TriggerControllerButton(XINPUT_GAMEPAD_DPAD_RIGHT);
    return (selected + count + static_cast<int>(next) - static_cast<int>(previous)) % count;
}
// 決定キーはメニュー間で統一し、押した瞬間だけ実行する。
inline bool Confirm(const Engine::Input &input) {
    return input.TriggerKey(DIK_RETURN) || input.TriggerKey(DIK_SPACE) ||
           input.TriggerControllerButton(XINPUT_GAMEPAD_A);
}
}
