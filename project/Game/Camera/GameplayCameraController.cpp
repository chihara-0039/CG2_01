#include "GameplayCameraController.h"
#include <algorithm>
#include <cmath>
#include "GameplayCameraPresets.h"

#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif

// プレイ用の追従カメラを準備し、初期値と必要なリソースを設定する。
void GameplayCameraController::Initialize() {
    cameraAngle_ = 6.267f;
    cameraPitch_ = 0.400f;
    cameraFov_ = 0.55f;

    cameraPivot_ = {4.0f, 9.0f, 4.5f};
    cameraDistance_ = 35.0f;
    cameraHeight_ = 20.0f;

    followPlayerMode_ = true;
    cameraDirty_ = true;
}

// 追従設定と視点入力から、目標の注視点・角度・距離を更新する。
void GameplayCameraController::Update(Input *input, Camera *camera, WinApp *winApp, Player *player,
                                      bool placementMode) {
    if (!input || !camera || !winApp || !player) {
        return;
    }

    const auto &mouse = input->GetMouseState();

    // Alt中はカーソル操作を優先し、マウスの視点移動とズームを止める。
    bool isGuiCaptured = input->PushKey(DIK_LMENU) || input->PushKey(DIK_RMENU);
#if defined(USE_IMGUI) && !defined(NDEBUG)
    if (ImGui::GetCurrentContext()) {
        isGuiCaptured = isGuiCaptured || ImGui::GetIO().WantCaptureMouse;
    }
#endif

    isGuiCaptured = !input->PrepareCameraMouseLook(isGuiCaptured);

    bool hasCameraParameterChanged = false;
    const GamePadState &gamePad = input->GetGamePadState();

    if (followPlayerMode_) {
        // プレイヤー追従時は、上半身付近をカメラの注視点にする。
        Vector3 targetPivot = player->GetPosition();
        targetPivot.y += controls_.targetHeight;

        if (std::abs(cameraPivot_.x - targetPivot.x) > 0.001f || std::abs(cameraPivot_.y - targetPivot.y) > 0.001f ||
            std::abs(cameraPivot_.z - targetPivot.z) > 0.001f) {
            cameraPivot_ = targetPivot;
            hasCameraParameterChanged = true;
        }
    }

    if (!isGuiCaptured && mouse.wheel != 0) {
        float minFov = minFov_;
        float maxFov = maxFov_;

        if (currentStageIndex_ == 3) {
            minFov = 0.25f;
            maxFov = 0.80f;
        }

        const float zoomStep = (maxFov - minFov) / 5.0f;
        if (mouse.wheel > 0) {
            cameraFov_ -= zoomStep;
        } else if (mouse.wheel < 0) {
            cameraFov_ += zoomStep;
        }

        cameraFov_ = std::clamp(cameraFov_, minFov, maxFov);
        camera->SetFov(cameraFov_);
        hasCameraParameterChanged = true;
    }

    // マウスを使わない操作向けに、Q/Eでも段階的にズームできるようにする。
    if (!placementMode && (input->PushKey(DIK_Q) || input->PushKey(DIK_E))) {
        float minFov = minFov_;
        float maxFov = maxFov_;
        if (currentStageIndex_ == 3) {
            minFov = 0.25f;
            maxFov = 0.80f;
        }
        const float keyboardZoomSpeed = controls_.keyboardZoom;
        cameraFov_ += input->PushKey(DIK_Q) ? keyboardZoomSpeed : -keyboardZoomSpeed;
        cameraFov_ = std::clamp(cameraFov_, minFov, maxFov);
        camera->SetFov(cameraFov_);
        hasCameraParameterChanged = true;
    }

    // 画面端のガイド領域を左クリックした時だけ、カメラを段階的に回転させる。
    if (!placementMode && mouse.buttons[0] && !mouse.buttons[1] && !isGuiCaptured) {
        RECT clientRect;
        GetClientRect(winApp->GetHwnd(), &clientRect);

        float currentClientWidth = static_cast<float>(clientRect.right - clientRect.left);
        float currentClientHeight = static_cast<float>(clientRect.bottom - clientRect.top);

        if (currentClientWidth > 0.0f && currentClientHeight > 0.0f) {
            float windowScaleX = static_cast<float>(WinApp::kWindowWidth) / currentClientWidth;
            float windowScaleY = static_cast<float>(WinApp::kWindowHeight) / currentClientHeight;
            float scaledMouseX = static_cast<float>(mouse.posX) * windowScaleX;
            float scaledMouseY = static_cast<float>(mouse.posY) * windowScaleY;

#ifdef NDEBUG
            float mouseX =
                static_cast<float>(mouse.posX) * (static_cast<float>(WinApp::kClientWidth) / currentClientWidth);

            float mouseY =
                static_cast<float>(mouse.posY) * (static_cast<float>(WinApp::kClientHeight) / currentClientHeight);
#else
            float debugViewportOffsetX = static_cast<float>(WinApp::kWindowWidth - WinApp::kClientWidth) / 2.0f;
            float mouseX = scaledMouseX - debugViewportOffsetX;
            float mouseY = scaledMouseY;
#endif

            float screenWidth = static_cast<float>(WinApp::kClientWidth);
            float screenHeight = static_cast<float>(WinApp::kClientHeight);

            float edgeRatio = 0.1f;
            float leftGuideX = screenWidth * edgeRatio * 0.5f;
            float rightGuideX = screenWidth * (1.0f - edgeRatio * 0.5f);
            float topGuideY = screenHeight * edgeRatio * 0.5f;
            float bottomGuideY = screenHeight * (1.0f - edgeRatio * 0.5f);

            float centerX = screenWidth * 0.5f;
            float centerY = screenHeight * 0.5f;

            const float rotateSpeed = controls_.keySpeed;
            float minPitch = 0.3f;
            float maxPitch = 1.5f;

            if (currentStageIndex_ == 3) {
                minPitch = 0.2f; // 高低差の大きいステージでは少し下まで見られるようにする。
                maxPitch = 1.5f;
            }

            const float hitSize = 90.0f;
            const float halfHitSize = hitSize * 0.5f;

#ifdef NDEBUG
            Vector2 leftGuideOffset = {0.0f, 0.0f};
            Vector2 rightGuideOffset = {-40.0f, 0.0f};
            Vector2 upGuideOffset = {0.0f, 0.0f};
            Vector2 downGuideOffset = {0.0f, -60.0f};
#else
            Vector2 leftGuideOffset = {0.0f, 0.0f};
            Vector2 rightGuideOffset = {-20.0f, 0.0f};
            Vector2 upGuideOffset = {0.0f, 0.0f};
            Vector2 downGuideOffset = {0.0f, -20.0f};
#endif

            auto isMouseInsideGuide = [&](float guideCenterX, float guideCenterY) {
                return mouseX >= guideCenterX - halfHitSize && mouseX <= guideCenterX + halfHitSize &&
                       mouseY >= guideCenterY - halfHitSize && mouseY <= guideCenterY + halfHitSize;
            };

            bool hitLeftGuide = isMouseInsideGuide(leftGuideX + leftGuideOffset.x, centerY + leftGuideOffset.y);
            bool hitRightGuide = isMouseInsideGuide(rightGuideX + rightGuideOffset.x, centerY + rightGuideOffset.y);
            bool hitUpGuide = isMouseInsideGuide(centerX + upGuideOffset.x, topGuideY + upGuideOffset.y);
            bool hitDownGuide = isMouseInsideGuide(centerX + downGuideOffset.x, bottomGuideY + downGuideOffset.y);

            struct GuideAction { bool hit; float *value; float delta; };
            const std::array<GuideAction, 4> actions{{
                {hitLeftGuide, &cameraAngle_, rotateSpeed}, {hitRightGuide, &cameraAngle_, -rotateSpeed},
                {hitUpGuide, &cameraPitch_, -rotateSpeed}, {hitDownGuide, &cameraPitch_, rotateSpeed}
            }};
            for (const auto &action : actions) {
                if (action.hit) {
                    *action.value += action.delta;
                    hasCameraParameterChanged = true;
                    break;
                }
            }

            cameraPitch_ = std::clamp(cameraPitch_, minPitch, maxPitch);
        }
    }

    // ボタン不要で視点を動かす。左右は矢印キーと同じ向きにし、移動量を直接反映する。
    if (!isGuiCaptured && (mouse.x != 0 || mouse.y != 0)) {
        cameraAngle_ += static_cast<float>(mouse.x) * controls_.mouseSpeed;
        cameraPitch_ += static_cast<float>(mouse.y) * controls_.mouseSpeed;
        hasCameraParameterChanged = true;
    }

    // 画面上の矢印操作と同じ回転をキーボードの矢印キーでも行えるようにする。
    // LEFT/RIGHTは注視点を中心とする水平旋回、UP/DOWNは上下角度を担当する。
    const float keyRotateSpeed = controls_.keySpeed;
    if (input->PushKey(DIK_LEFT)) {
        cameraAngle_ -= keyRotateSpeed;
        hasCameraParameterChanged = true;
    }
    if (input->PushKey(DIK_RIGHT)) {
        cameraAngle_ += keyRotateSpeed;
        hasCameraParameterChanged = true;
    }
    if (input->PushKey(DIK_UP)) {
        cameraPitch_ -= keyRotateSpeed;
        hasCameraParameterChanged = true;
    }
    if (input->PushKey(DIK_DOWN)) {
        cameraPitch_ += keyRotateSpeed;
        hasCameraParameterChanged = true;
    }

    // Xbox右スティックで、現在の矢印キー操作と同じ向きにカメラを回す。
    // Input側でデッドゾーン処理済みなので、微小なドリフトだけ追加で除外する。
    if (gamePad.connected) {
        const float stickRotateSpeed = controls_.stickSpeed;
        if (std::abs(gamePad.rightStickX) > 0.05f) {
            cameraAngle_ += gamePad.rightStickX * stickRotateSpeed;
            hasCameraParameterChanged = true;
        }
        if (std::abs(gamePad.rightStickY) > 0.05f) {
            cameraPitch_ -= gamePad.rightStickY * stickRotateSpeed;
            hasCameraParameterChanged = true;
        }

        // 右トリガーでズームイン、左トリガーでズームアウトする。
        const float triggerZoom = gamePad.rightTrigger - gamePad.leftTrigger;
        if (std::abs(triggerZoom) > 0.02f) {
            float minFov = minFov_;
            float maxFov = maxFov_;
            if (currentStageIndex_ == 3) {
                minFov = 0.25f;
                maxFov = 0.80f;
            }

            cameraFov_ -= triggerZoom * controls_.triggerZoom;
            cameraFov_ = std::clamp(cameraFov_, minFov, maxFov);
            camera->SetFov(cameraFov_);
            hasCameraParameterChanged = true;
        }
    }

    // ステージ3は地形を見下ろしやすいよう、ほかのステージより少し低い角度を許可する。
    const float keyboardMinPitch = currentStageIndex_ == 3 ? 0.2f : 0.3f;
    cameraPitch_ = std::clamp(cameraPitch_, keyboardMinPitch, 1.5f);

    // 入力や追従対象に変化がないフレームでは、三角関数計算とCameraへの反映を省く。
    if (!hasCameraParameterChanged && !cameraDirty_) {
        return;
    }

    ApplyCamera(camera);
    cameraDirty_ = false;
}

// 目標角度と距離からカメラ位置を求め、現在の追従設定へ反映する。
void GameplayCameraController::ApplyCamera(Camera *camera) {
    if (!camera) {
        return;
    }

    Vector3 targetPosition = cameraPivot_;

    Vector3 cameraPosition;
    // 画角だけの拡大では距離フォグが晴れないため、実カメラも緩やかに寄せる。
    const float dolly = std::clamp(cameraFov_ / (std::max)(referenceFov_, .1f), .75f, 1.3f);
    cameraPosition.x = targetPosition.x - std::cos(cameraPitch_) * std::sin(cameraAngle_) * cameraDistance_ * dolly;
    cameraPosition.y = targetPosition.y + std::sin(cameraPitch_) * cameraHeight_ * dolly;
    cameraPosition.z = targetPosition.z - std::cos(cameraPitch_) * std::cos(cameraAngle_) * cameraDistance_ * dolly;

    camera->SetPosition(cameraPosition);

    Vector3 cameraToTarget = {targetPosition.x - cameraPosition.x, targetPosition.y - cameraPosition.y,
                              targetPosition.z - cameraPosition.z};

    float cameraYaw = std::atan2(cameraToTarget.x, cameraToTarget.z);
    float horizontalDistance = std::sqrt(cameraToTarget.x * cameraToTarget.x + cameraToTarget.z * cameraToTarget.z);
    float cameraPitch = -std::atan2(cameraToTarget.y, horizontalDistance);

    camera->SetRotation({cameraPitch, cameraYaw, 0.0f});
}

// ステージとプレイヤーに合う注視点・角度・距離へカメラを戻す。
void GameplayCameraController::ResetCamera(Camera *camera, Player *player, const StageMap &stageMap, int stageIndex) {
    if (!camera || !player) {
        return;
    }

    followPlayerMode_ = true;
    currentStageIndex_ = stageIndex;

    float stageWidth = static_cast<float>(stageMap.GetWidth());
    float stageHeight = static_cast<float>(stageMap.GetHeight());
    float stageDepth = static_cast<float>(stageMap.GetDepth());
    float maxStageSize = (std::max)(stageWidth, stageDepth);

    const auto found = std::find_if(presets_.begin(), presets_.end(), [stageIndex](const auto &p) { return p.stage == stageIndex; });
    const auto &preset = found != presets_.end() ? *found : fallback_;
    const std::array<float, 2> distanceUnits{{maxStageSize, 1.f}};
    const float unit = distanceUnits[static_cast<size_t>(preset.unit)];

    // ステージ開始時はプレイヤーの上半身付近を注視点にする。
    Vector3 playerPivotPosition = player->GetPosition();
    playerPivotPosition.y += controls_.targetHeight;
    cameraPivot_ = playerPivotPosition;

    cameraAngle_ = preset.angle;
    cameraPitch_ = preset.pitch;
    // 見回しは開始演出が担当し、プレイ開始カメラはプレイヤーを見失わない距離に収める。
    cameraDistance_ = std::clamp(unit * preset.distance, 8.0f, 36.0f);
    cameraHeight_ = std::clamp(unit * preset.height, 6.0f, 24.0f);
    cameraFov_ = preset.fov;
    referenceFov_ = preset.fov;

    enableWallTransparency_ = preset.wallTransparency;
    wallTransparencyAlpha_ = preset.wallAlpha;

    initialPivotYOffset_ = cameraPivot_.y - player->GetPosition().y;

    camera->SetFov(cameraFov_);
    ApplyCamera(camera);
    camera->Update();

    cameraDirty_ = false;
}
