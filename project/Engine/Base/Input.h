#pragma once
#include <Windows.h>
#include <wrl.h>
// 使用するDirectInput 8を明示し、SDKの既定値に依存しない。
#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h> // DirectInput のヘッダー
#include <Xinput.h>
#include <initializer_list>
#include "WinApp.h"

// 入力ライブラリをリンクする。
#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "xinput.lib")

namespace Engine {
struct MouseState {
    LONG x, y;       // 前フレームからのマウス移動量
    int wheel;       // ホイール回転量
    bool buttons[3]; // 0:左, 1:右, 2:中央

    // ウィンドウクライアント座標上の現在位置。
    LONG posX, posY;
};

struct GamePadState {
    bool connected = false;
    WORD buttons = 0;
    WORD prevButtons = 0;
    float leftStickX = 0.0f;
    float leftStickY = 0.0f;
    float rightStickX = 0.0f;
    float rightStickY = 0.0f;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
};

enum class ActiveInputDevice {
    KeyboardMouse,
    GamePad
};

class Input {
  public:
    // COM オブジェクトを安全に扱うための別名。
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

  public:
    // キーボードのDirectInput、マウスのRaw Input、パッドのXInputを準備する。
    void Initialize(WinApp *winApp);

    // キーボード、マウス、ゲームパッドの状態を1フレーム分更新する。
    void Update();
    // 検証・リプレイ用の一フレームを反映し、前回キーとスティックの範囲も内部で管理する。
    void ApplyPlaybackFrame(float stickX, float stickY, const std::initializer_list<BYTE> &keys = {});
    // 再生用マウス入力を反映する。不正なボタン番号では何も変更しない。
    bool ApplyPlaybackMouse(LONG x, LONG y, int button = -1);
    // 視点操作中だけ端のカーソルを戻す。Alt・UI・フォーカス喪失では解除する。
    bool PrepareCameraMouseLook(bool guiCaptured, bool middleDrag = false);
    void FinishCameraMouseLookFrame();
    RECT CameraMouseRegion() const;

    // 指定キーが現在押されているかを返す。
    // keyNumber: DIK_SPACE などの DirectInput キーコード。
    bool PushKey(BYTE keyNumber) const;

    // 指定キーがこのフレームで押された瞬間かを返す。
    bool TriggerKey(BYTE keyNumber) const;

    // 直近のマウス状態を取得する。
    const MouseState &GetMouseState() const { return mouseState_; }

    // 直近のゲームパッド状態を取得する。
    const GamePadState &GetGamePadState() const { return gamePadState_; }

    // Xbox コントローラーが接続されているかを返す。
    bool IsGamePadConnected() const { return gamePadState_.connected; }

    // 指定コントローラーボタンが現在押されているかを返す。
    bool PushControllerButton(WORD button) const;

    // 指定コントローラーボタンがこのフレームで押された瞬間かを返す。
    bool TriggerControllerButton(WORD button) const;

    // 最後に実際の操作があった入力機器を返す。接続状態だけでは切り替えない。
    ActiveInputDevice GetActiveInputDevice() const { return activeInputDevice_; }
    bool IsUsingGamePad() const { return activeInputDevice_ == ActiveInputDevice::GamePad; }

  private:
    float NormalizeStickAxis(SHORT value, SHORT deadZone) const;
    float NormalizeTrigger(BYTE value) const;

    WinApp *winApp_ = nullptr;
    bool cameraMouseActive_ = false, cameraMouseRequested_ = false, cameraMouseMiddleDrag_ = false;
    bool rawMouseEnabled_ = false, previousCursorValid_ = false;
    POINT previousCursor_{};
    void RecenterCameraMouse();

    ComPtr<IDirectInput8> directInput_;
    ComPtr<IDirectInputDevice8> keyboard_;

    MouseState mouseState_ = {};     // 毎フレーム更新されるマウス入力状態
    GamePadState gamePadState_ = {}; // 毎フレーム更新されるゲームパッド入力状態
    ActiveInputDevice activeInputDevice_ = ActiveInputDevice::KeyboardMouse;

    // キーボード入力状態。DirectInput の全キー 256 個を保持する。
    BYTE key_[256] = {};
    BYTE keyPre_[256] = {}; // 1フレーム前のキー状態。トリガー判定に使う。
};

} // namespace Engine
