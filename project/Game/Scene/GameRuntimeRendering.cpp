#include "EditorWorkspaceLayout.h"
#include "MathConstants.h"
// 描画パスと可視化処理を、更新・ゲーム進行から分離する。
#include "GameRuntime.h"
#include <algorithm>
#include <cmath>
#ifdef USE_IMGUI
#include "externals/imgui/imgui.h"
#endif
#include "../Environment/WeatherPresetManager.h"

namespace {
#if defined(USE_IMGUI) && !defined(NDEBUG)
// ImGuiのワークスペースと一致する、左上シーンビューの描画領域を求める。
struct EditorViewportRect {
    float x;
    float y;
    float width;
    float height;
};

// エディタのパネルを除いた、3D表示領域の矩形を求める。
EditorViewportRect GetEditorViewportRect(bool stageEditor) {
    const auto display = ImGui::GetIO().DisplaySize;
    const auto layout = EditorWorkspaceLayout::Make(display.x, display.y, stageEditor);
    return {layout.viewportX, layout.viewportY, layout.viewportWidth, layout.viewportHeight};
}

// エディタの表示領域へ、ビューポートと描画範囲を設定する。
void SetEditorSceneViewport(ID3D12GraphicsCommandList *commandList, bool stageEditor) {
    const EditorViewportRect rect = GetEditorViewportRect(stageEditor);
    const D3D12_VIEWPORT viewport = {rect.x, rect.y, rect.width, rect.height, 0.0f, 1.0f};
    const D3D12_RECT scissor = {static_cast<LONG>(rect.x), static_cast<LONG>(rect.y),
                                static_cast<LONG>(rect.x + rect.width), static_cast<LONG>(rect.y + rect.height)};
    commandList->RSSetViewports(1, &viewport);
    commandList->RSSetScissorRects(1, &scissor);
}
#endif
} // namespace

void GameRuntime::DrawCollisionDebugBoxes() {
#ifdef USE_IMGUI
    if (!debugFlags_.showCollisionBoxes || !camera_ || !player_ ||
        (currentMode_ != AppMode::GamePlay && currentMode_ != AppMode::GamePlayBlockPlace &&
         currentMode_ != AppMode::StageEditor && currentMode_ != AppMode::SkinningEditor)) {
        return;
    }

    ImDrawList *drawList = ImGui::GetForegroundDrawList();
    if (!drawList) {
        return;
    }

    const Engine::Matrix4x4 viewProjection =
        Engine::Math::Multiply(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());

#ifdef NDEBUG
    const float viewportLeft = 0.0f;
    const float viewportTop = 0.0f;
    const float viewportWidth = ImGui::GetIO().DisplaySize.x;
    const float viewportHeight = ImGui::GetIO().DisplaySize.y;
#else
    const EditorViewportRect editorViewport = GetEditorViewportRect(currentMode_ == AppMode::StageEditor);
    const float viewportLeft = editorViewport.x;
    const float viewportTop = editorViewport.y;
    const float viewportWidth = editorViewport.width;
    const float viewportHeight = editorViewport.height;
#endif

    drawList->PushClipRect(ImVec2(viewportLeft, viewportTop),
                           ImVec2(viewportLeft + viewportWidth, viewportTop + viewportHeight), true);

    auto project = [&](const Engine::Vector3 &point, ImVec2 &screen) {
        const float clipX = point.x * viewProjection.m[0][0] + point.y * viewProjection.m[1][0] +
                            point.z * viewProjection.m[2][0] + viewProjection.m[3][0];
        const float clipY = point.x * viewProjection.m[0][1] + point.y * viewProjection.m[1][1] +
                            point.z * viewProjection.m[2][1] + viewProjection.m[3][1];
        const float clipW = point.x * viewProjection.m[0][3] + point.y * viewProjection.m[1][3] +
                            point.z * viewProjection.m[2][3] + viewProjection.m[3][3];
        if (clipW <= 0.01f) {
            return false;
        }

        const float ndcX = clipX / clipW;
        const float ndcY = clipY / clipW;
        screen.x = viewportLeft + (ndcX * 0.5f + 0.5f) * viewportWidth;
        screen.y = viewportTop + (-ndcY * 0.5f + 0.5f) * viewportHeight;
        return true;
    };

    auto drawBox = [&](const Engine::Vector3 &minimum, const Engine::Vector3 &maximum, ImU32 color) {
        const Engine::Vector3 corners[8] = {{minimum.x, minimum.y, minimum.z}, {maximum.x, minimum.y, minimum.z},
                                            {maximum.x, maximum.y, minimum.z}, {minimum.x, maximum.y, minimum.z},
                                            {minimum.x, minimum.y, maximum.z}, {maximum.x, minimum.y, maximum.z},
                                            {maximum.x, maximum.y, maximum.z}, {minimum.x, maximum.y, maximum.z}};
        ImVec2 projected[8];
        for (int i = 0; i < 8; ++i) {
            if (!project(corners[i], projected[i])) {
                return;
            }
        }

        constexpr int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                       {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto &edge : kEdges) {
            drawList->AddLine(projected[edge[0]], projected[edge[1]], color, 2.0f);
        }
    };

    if (currentMode_ == AppMode::SkinningEditor) {
        for (const WorldCollisionBox &collider : skinningEditor_.BuildWorldCollisionBoxes()) {
            drawBox(collider.minimum, collider.maximum, IM_COL32(60, 210, 255, 240));
        }
        drawList->PopClipRect();
        return;
    }

    const Engine::Vector3 playerPosition = player_->GetPosition();
    const Engine::Vector3 playerRadius = player_->GetRadius();
    drawBox({playerPosition.x - playerRadius.x, playerPosition.y, playerPosition.z - playerRadius.z},
            {playerPosition.x + playerRadius.x, playerPosition.y + playerRadius.y * 2.0f,
             playerPosition.z + playerRadius.z},
            IM_COL32(80, 255, 120, 255));

    for (const WorldCollisionBox &collider : blenderRuntimeLevel_.GetCollisionBoxes()) {
        drawBox(collider.minimum, collider.maximum, IM_COL32(60, 210, 255, 240));
    }
    if (blenderRuntimeLevel_.HasPlayerSpawn()) {
        const Engine::Vector3 &runtimePlayerSpawn = blenderRuntimeLevel_.GetPlayerSpawn();
        const Engine::Vector3 halfSize{0.2f, 0.2f, 0.2f};
        drawBox(
            {runtimePlayerSpawn.x - halfSize.x, runtimePlayerSpawn.y - halfSize.y, runtimePlayerSpawn.z - halfSize.z},
            {runtimePlayerSpawn.x + halfSize.x, runtimePlayerSpawn.y + halfSize.y, runtimePlayerSpawn.z + halfSize.z},
            IM_COL32(255, 80, 220, 255));
    }

    constexpr int kDebugRange = 12;
    const int centerX = static_cast<int>(std::floor(playerPosition.x + 0.5f));
    const int centerY = static_cast<int>(std::floor(playerPosition.y));
    const int centerZ = static_cast<int>(std::floor(playerPosition.z + 0.5f));
    const int minX = (std::max)(0, centerX - kDebugRange);
    const int maxX = (std::min)(stageMap_.GetWidth() - 1, centerX + kDebugRange);
    const int minY = (std::max)(0, centerY - kDebugRange);
    const int maxY = (std::min)(stageMap_.GetHeight() - 1, centerY + kDebugRange);
    const int minZ = (std::max)(0, centerZ - kDebugRange);
    const int maxZ = (std::min)(stageMap_.GetDepth() - 1, centerZ + kDebugRange);

    for (int y = minY; y <= maxY; ++y) {
        for (int z = minZ; z <= maxZ; ++z) {
            for (int x = minX; x <= maxX; ++x) {
                const MapCell *cell = stageMap_.GetCell(x, y, z);
                if (!cell || cell->isHidden) {
                    continue;
                }
                const bool pBlockCollision = cell->type == BlockType::PBlock && !stageMap_.IsPSwitchActive();
                if (!cell->isSolid && !pBlockCollision) {
                    continue;
                }

                Engine::Vector3 center = {static_cast<float>(x), static_cast<float>(y) + 0.5f, static_cast<float>(z)};
                if (cell->type == BlockType::MovingFloor) {
                    center.x += cell->currentOffsetX;
                    center.y += cell->currentOffsetY;
                    center.z += cell->currentOffsetZ;
                }
                drawBox({center.x - 0.5f, center.y - 0.5f, center.z - 0.5f},
                        {center.x + 0.5f, center.y + 0.5f, center.z + 0.5f}, IM_COL32(255, 170, 40, 230));
            }
        }
    }
    drawList->PopClipRect();
#endif
}

// ゲーム全体の表示対象を選び、描画コマンドを記録する。
void GameRuntime::Draw() {
    auto commandList = dxCommon_->GetCommandList();

    Engine::Vector4 skyTint = {1.0f, 1.0f, 1.0f, 1.0f};
    const bool usesStageWeather = currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay ||
                                  currentMode_ == AppMode::GameClear || currentMode_ == AppMode::GamePlayBlockPlace;
    if (currentMode_ == AppMode::Title && titleDayNightActive_) {
        skyTint = gameplaySkyTint_;
    } else if (usesStageWeather) {
        if (gameplayDayNightActive_) {
            skyTint = gameplaySkyTint_;
        } else if (const WeatherPreset *preset =
                       WeatherPresetManager::GetInstance().GetPresetByName(stageMap_.GetWeatherPresetName())) {
            skyTint = {std::clamp(preset->skyColor.x * preset->skyBrightness, 0.0f, 2.0f),
                       std::clamp(preset->skyColor.y * preset->skyBrightness, 0.0f, 2.0f),
                       std::clamp(preset->skyColor.z * preset->skyBrightness, 0.0f, 2.0f), preset->skyColor.w};
        }
    } else if (postProcessInitialized_ && postProcess_.GetSkyboxLinkMode() == 1) {
        skyTint = postProcess_.GetClearColor();
    }

    // 天候の色と明るさは、メッシュ天球とキューブマップの両方へ同じ値を渡す。
    if (skydomeObject_) {
        skydomeObject_->SetColor(skyTint);
    }
    if (skybox_) {
        skybox_->SetColor(skyTint);
    }

    const Engine::Matrix4x4 &lightVP = lightCamera_->GetViewProjectionMatrix();

    shadowMap_->PreDraw(commandList);
    commandList->SetGraphicsRootSignature(object3dCommon_->GetRootSignature());
    commandList->SetPipelineState(object3dCommon_->GetShadowPipelineState());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    for (auto &obj : objectList_) {
        if (obj) {
            obj->DrawShadow(lightVP);
        }
    }
    if (player_ &&
        (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace ||
         currentMode_ == AppMode::DebugView) &&
        (!startIntro_ || startIntro_->IsPlayerVisible())) {
        player_->DrawShadow(lightVP);
    }
    if (currentMode_ == AppMode::SkinningEditor && skinningEditorInitialized_) {
        skinningEditor_.DrawShadow(lightVP);
    }
    DrawRuntimeLevelShadows(lightVP);
    const bool showNativeStageShadow = !(currentMode_ == AppMode::StageEditor && blenderStageActive_);
    if (stageRenderer_ && showNativeStageShadow) {
        stageRenderer_->DrawShadow(lightVP);
    }

    shadowMap_->PostDraw(commandList);

    if (postProcessInitialized_ && postProcess_.IsEnabled()) {
        postProcess_.BeginRender(commandList, dxCommon_.get());
        RenderScene();
        postProcess_.EndRender(commandList);
        dxCommon_->PreDraw(false);
#if defined(USE_IMGUI) && !defined(NDEBUG)
        SetEditorSceneViewport(commandList, currentMode_ == AppMode::StageEditor);
#endif
        postProcess_.DrawToBackBuffer(commandList, camera_->GetProjectionMatrix());
    } else {
#if defined(NDEBUG) || !defined(USE_IMGUI)
        D3D12_VIEWPORT viewport = {
            0.0f, 0.0f, (float)Engine::WinApp::kWindowWidth, (float)Engine::WinApp::kWindowHeight, 0.0f, 1.0f};
        D3D12_RECT scissor = {0, 0, Engine::WinApp::kWindowWidth, Engine::WinApp::kWindowHeight};
#else
        const EditorViewportRect editorViewport = GetEditorViewportRect(currentMode_ == AppMode::StageEditor);
        D3D12_VIEWPORT viewport = {
            editorViewport.x, editorViewport.y, editorViewport.width, editorViewport.height, 0.0f, 1.0f};
        D3D12_RECT scissor = {static_cast<LONG>(editorViewport.x), static_cast<LONG>(editorViewport.y),
                              static_cast<LONG>(editorViewport.x + editorViewport.width),
                              static_cast<LONG>(editorViewport.y + editorViewport.height)};
#endif
        commandList->RSSetViewports(1, &viewport);
        commandList->RSSetScissorRects(1, &scissor);
        dxCommon_->PreDraw();
        RenderScene();
    }

    if (currentMode_ == AppMode::GameClear && sceneManager_) {
        // 画面効果の描画時はDSVが外れているため、本の前後判定用に接続し直す。
        dxCommon_->BindBackBufferWithDepth();
        const auto dsv = dxCommon_->GetDsvHeap()->GetCPUDescriptorHandleForHeapStart();
        commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        object3dCommon_->PreDrawBook();
        commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
        sceneManager_->Draw(*this);
    }
    RenderUi();
    DrawPlayerOcclusionMarker();
    DrawCollisionDebugBoxes();
    DrawCaptureOverlay();
    if (currentMode_ == AppMode::GamePlay && startIntro_ && startIntro_->IsActive()) {
        spriteCommon_->PreDraw();
        startIntro_->Draw();
    }
    if (currentMode_ == AppMode::GamePlay && gameOver_ && gameOver_->IsActive()) {
        spriteCommon_->PreDraw();
        gameOver_->Draw();
    }
    // すべての3D描画・HUDより後に描き、シーン全体を自然に暗転させる。
    if (sceneFadeSprite_ && sceneFade_.Alpha() > 0.0f) {
        spriteCommon_->PreDraw();
        sceneFadeSprite_->Draw();
        if (useRecoveryTransition_ && recoveryTransition_) {
            recoveryTransition_->Draw();
        }
    }

#ifdef USE_IMGUI
    dxCommon_->EndImGui();
#endif
    dxCommon_->PostDraw();
}

// 背景・地形・影・プレイヤーなど、現在のシーンの3D描画を記録する。
void GameRuntime::RenderScene() {
    auto commandList = dxCommon_->GetCommandList();

    if (!debugFlags_.show3DObjects && currentMode_ != AppMode::EffectPreview &&
        currentMode_ != AppMode::EffectShowcase && currentMode_ != AppMode::PostEffectShowcase) {
        return;
    }

    ID3D12DescriptorHeap *heaps[] = {textureManager_->GetSrvHeap()};
    commandList->SetDescriptorHeaps(1, heaps);
    object3dCommon_->PreDraw();
    commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());

    if (currentMode_ == AppMode::EffectPreview || currentMode_ == AppMode::EffectShowcase) {
        if (terrainObject_) {
            terrainObject_->Draw();
        }
        if (debugFlags_.showParticles && !IsWindowInactive()) {
            ID3D12DescriptorHeap *particleHeaps[] = {textureManager_->GetSrvHeap()};
            commandList->SetDescriptorHeaps(1, particleHeaps);
            particleManager_->Draw();
        }
        return;
    }

    if (currentMode_ == AppMode::PostEffectShowcase) {
        if (terrainObject_) {
            terrainObject_->Draw();
        }
        if (player_) {
            player_->Draw();
        }
        return;
    }

    DrawSkyboxForFrame();

    if (currentMode_ == AppMode::StageSelect) {
        if (stageSelect_) {
            stageSelect_->Draw();
        }
    } else if (currentMode_ == AppMode::SkinningEditor && skinningEditorInitialized_) {
        if (terrainObject_ && debugFlags_.showTerrain) {
            terrainObject_->Draw();
        }
        skinningEditor_.Draw(object3dCommon_.get(), camera_.get());
    } else {
        const bool isGameMode = currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay ||
                                currentMode_ == AppMode::GamePlayBlockPlace || currentMode_ == AppMode::EffectPreview;

        const bool showNativeStage = !(currentMode_ == AppMode::StageEditor && blenderStageActive_);
        if (isGameMode && stageRenderer_ && showNativeStage) {
            stageRenderer_->Draw();
            stageRenderer_->DrawTransparent();
            object3dCommon_->PreDraw();
            commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
        }

        DrawRuntimeLevelObjects();
        if (currentMode_ == AppMode::GamePlay && startIntro_) {
            startIntro_->DrawLaunchCloud(camera_->GetViewMatrix(), camera_->GetProjectionMatrix(),
                                         lightCamera_->GetViewProjectionMatrix());
        }

        if (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::EffectPreview) {
            if (player_ && (!startIntro_ || startIntro_->IsPlayerVisible()) &&
                (!useFirstPersonCamera_ || (startIntro_ && startIntro_->BlocksInput()) ||
                 (gameOver_ && gameOver_->IsActive()))) {
                if (ShouldShowPlayerOcclusion()) {
                    object3dCommon_->PreDrawPlayerHighlight();
                    player_->DrawHighlight();
                    object3dCommon_->PreDraw();
                    commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
                }
                // Draw visible fragments last, so the player never occludes their own highlight.
                player_->Draw();
                if (isGoalReached_ && starGetPresentation_.Active()) {
                    object3dCommon_->PreDraw();
                    commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
                    starGetPresentation_.Draw(*camera_, lightCamera_->GetViewProjectionMatrix());
                }
            }

            if (!isGoalReached_ && !dioramaCapture_ && currentMode_ == AppMode::GamePlay && gameplayUIManager_ &&
                !(gameOver_ && gameOver_->IsActive()) && !(startIntro_ && startIntro_->BlocksInput())) {
                gameplayUIManager_->Draw3DPrompts(true, player_.get(), object3dCommon_.get(), commandList,
                                                  shadowMap_->GetSrvHandle());
            }
        }

        if (showNativeStage && (currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlayBlockPlace) &&
            mapCursor_) {
            mapCursor_->Draw();
        }

        if (currentMode_ == AppMode::DebugView) {
            if (terrainObject_ && debugFlags_.showTerrain) {
                terrainObject_->Draw();
            }
            if (debugFlags_.show3DObjects) {
                for (auto &obj : objectList_) {
                    if (obj) {
                        obj->Draw();
                    }
                }
            }
            if (player_) {
                player_->Draw();
            }
            if (skinningEditorInitialized_) {
                skinningEditor_.DrawDebugViewAttachments();
            }
        }
    }

    // 天体を雲の奥へ描き、半透明雲による遮蔽を反映する。
    if (sceneManager_) {
        object3dCommon_->PreDraw();
        commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
        sceneManager_->DrawBackground(*this);
    }

    if (debugFlags_.showParticles && !IsWindowInactive()) {
        ID3D12DescriptorHeap *particleHeaps[] = {textureManager_->GetSrvHeap()};
        commandList->SetDescriptorHeaps(1, particleHeaps);
        particleManager_->Draw();
    }

    // The 3D journal is composited with its own depth after post effects.
    if (sceneManager_ && currentMode_ != AppMode::GameClear) {
        object3dCommon_->PreDraw();
        commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
        sceneManager_->Draw(*this);
    }

    if (debugFlags_.showSprite && currentMode_ == AppMode::DebugView) {
        spriteCommon_->PreDraw();
        if (sprite_) {
            sprite_->Draw();
        }
    }
}

// UI is composited after bloom/tonemapping, preserving authored ink and paper colours.
void GameRuntime::RenderUi() {
    // ステージ紹介中はチュートリアルや目標矢印で景色を遮らない。
    // 黒帯と回転幕はDraw側で別途描くため、この早期returnでも表示される。
    if (currentMode_ == AppMode::GamePlay && gameOver_ && gameOver_->IsActive()) {
        return;
    }
    if (currentMode_ == AppMode::GamePlay && startIntro_ && startIntro_->IsTouring()) {
        return;
    }

    if (currentMode_ == AppMode::GamePlay && isGoalReached_) {
        if (starGetSprite_) {
            spriteCommon_->PreDraw();
            starGetSprite_->Draw();
        }
        return;
    }
    if (dioramaCapture_) {
        // Explicitly opened inventory remains reviewable in capture footage.
        if (blockInventoryUI_ && blockInventoryUI_->IsActive()) {
            blockInventoryUI_->Draw();
        }
        return;
    }
    if (isGamePaused_) {
        spriteCommon_->PreDraw();
        const bool pad = input_ && input_->IsUsingGamePad();
        if (pad && pauseXboxSprite_) {
            pauseXboxSprite_->Draw();
        } else if (pauseKeyboardSprite_) {
            pauseKeyboardSprite_->Draw();
        }
        return;
    }
    if (showControlHelp_ && gameplayUIManager_ && !fogTrial_) {
        gameplayUIManager_->DrawSprites(currentMode_ == AppMode::GamePlay ||
                                            currentMode_ == AppMode::GamePlayBlockPlace,
                                        gameplayCameraController_.IsFollowPlayerMode());
    }

    if (blockInventoryUI_ && (currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace)) {
        blockInventoryUI_->Draw();
    }

    const bool isInventoryOpen = blockInventoryUI_ && blockInventoryUI_->IsActive();
    if ((currentMode_ == AppMode::GamePlay || currentMode_ == AppMode::GamePlayBlockPlace) && !isInventoryOpen &&
        !isGamePaused_ && !showControlHelp_ && keyProgressSprite_) {
        spriteCommon_->PreDraw();
        keyProgressSprite_->Draw();
    }
    const bool isUsingGamePad = input_ && input_->IsUsingGamePad();
    if (currentMode_ == AppMode::StageSelect) {
        spriteCommon_->PreDraw();
        if (isUsingGamePad && stageSelectGuideXboxSprite_) {
            stageSelectGuideXboxSprite_->Draw();
        } else if (stageSelectGuideSprite_) {
            stageSelectGuideSprite_->Draw();
        }
        if (stageSelectAccentSprite_) {
            stageSelectAccentSprite_->Draw();
        }
    }
    if (currentMode_ == AppMode::GamePlay && !isInventoryOpen && !fogTrial_) {
        spriteCommon_->PreDraw();
        if (isUsingGamePad && controllerTutorialSprite_) {
            controllerTutorialSprite_->Draw();
        } else if (tutorialSprite_) {
            tutorialSprite_->Draw();
        }
    }
    if (!isInventoryOpen && currentMode_ == AppMode::GamePlayBlockPlace) {
        spriteCommon_->PreDraw();
        if (isUsingGamePad && controllerPlacementTutorialSprite_) {
            controllerPlacementTutorialSprite_->Draw();
        } else if (placementTutorialSprite_) {
            placementTutorialSprite_->Draw();
        }
    }
    if (currentMode_ == AppMode::GamePlay && !isInventoryOpen && !isGamePaused_ && !isGoalReached_ &&
        hasGoalGuideTarget_ && goalDirectionSprite_ && !fogTrial_) {
        spriteCommon_->PreDraw();
        goalDirectionSprite_->Draw();
    }
    if (currentMode_ == AppMode::GameClear && gameClearCelebrationStarted_) {
        spriteCommon_->PreDraw();
        if (isUsingGamePad && clearGuideXboxSprite_) {
            clearGuideXboxSprite_->Draw();
        } else if (clearGuideSprite_) {
            clearGuideSprite_->Draw();
        }
    }
    if (currentMode_ == AppMode::GamePlay && isGoalReached_ && starGetSprite_) {
        spriteCommon_->PreDraw();
        starGetSprite_->Draw();
    }
    // The title uses the same paper control strip as the other screens.
    if (currentMode_ == AppMode::Title) {
        spriteCommon_->PreDraw();
        if (isUsingGamePad && menuExitXboxSprite_) {
            menuExitXboxSprite_->Draw();
        } else if (menuExitKeyboardSprite_) {
            menuExitKeyboardSprite_->Draw();
        }
    }
}

// 現在のシーンと天候に合わせて、空の背景を描画する。
void GameRuntime::DrawSkyboxForFrame() {
    if (fogTrial_ && currentMode_ == AppMode::GamePlay) {
        return;
    }
    auto commandList = dxCommon_->GetCommandList();
    if (debugFlags_.showSkybox && showSkyboxCubemap_ && skybox_) {
        skybox_->Draw();
        object3dCommon_->PreDraw();
        commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
    } else if (debugFlags_.showSkybox && skydomeObject_) {
        object3dCommon_->PreDrawSkydome();
        skydomeObject_->SetCamera(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
        skydomeObject_->Draw();
        object3dCommon_->PreDraw();
        commandList->SetGraphicsRootDescriptorTable(4, shadowMap_->GetSrvHandle());
    }
}

bool GameRuntime::ShouldShowPlayerOcclusion() const {
    return currentMode_ == AppMode::GamePlay && !isGoalReached_ && !isGamePaused_ && !useFirstPersonCamera_ &&
           player_ && camera_ && !(startIntro_ && startIntro_->BlocksInput()) && !(gameOver_ && gameOver_->IsActive());
}

// カメラからプレイヤーまでを検査し、遮っている地形があるか調べる。
bool GameRuntime::IsPlayerHiddenByWall() const {
    if (!player_ || !camera_) {
        return false;
    }
    const auto origin = camera_->GetPosition();
    for (float height : {0.15f, 0.8f, 1.4f}) {
        auto target = player_->GetPosition();
        target.y += height;
        const Engine::Vector3 delta{target.x - origin.x, target.y - origin.y, target.z - origin.z};
        const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        if (length < 0.01f) {
            continue;
        }
        for (float distance = 0.1f; distance < length - 0.1f; distance += 0.15f) {
            const float t = distance / length;
            const Engine::Vector3 sample{origin.x + delta.x * t, origin.y + delta.y * t, origin.z + delta.z * t};
            const auto *cell = stageMap_.GetCell(static_cast<int>(std::floor(sample.x + .5f)),
                                                 static_cast<int>(std::floor(sample.y + .5f)),
                                                 static_cast<int>(std::floor(sample.z + .5f)));
            if (cell && !cell->isHidden && cell->isSolid && cell->type != BlockType::MovingFloor) {
                return true;
            }
            if (!blenderStageActive_) {
                continue;
            }
            for (const auto &box : blenderRuntimeLevel_.GetCollisionBoxes()) {
                if (sample.x >= box.minimum.x && sample.x <= box.maximum.x && sample.y >= box.minimum.y &&
                    sample.y <= box.maximum.y && sample.z >= box.minimum.z && sample.z <= box.maximum.z) {
                    return true;
                }
            }
        }
    }
    return false;
}

// 遮蔽中のプレイヤー形状と足元印を描き、現在位置を示す。
void GameRuntime::DrawPlayerOcclusionMarker() {
    if (!ShouldShowPlayerOcclusion() || !IsPlayerHiddenByWall()) {
        return;
    }
    const auto vp = Engine::Math::Multiply(camera_->GetViewMatrix(), camera_->GetProjectionMatrix());
    float left = 0, top = 0, width = static_cast<float>(Engine::WinApp::kWindowWidth),
          height = static_cast<float>(Engine::WinApp::kWindowHeight);
#if defined(USE_IMGUI) && !defined(NDEBUG)
    const auto viewport = GetEditorViewportRect(currentMode_ == AppMode::StageEditor);
    left = viewport.x;
    top = viewport.y;
    width = viewport.width;
    height = viewport.height;
#endif
    const auto foot = player_->GetPosition();
    auto project = [&](const Engine::Vector3 &p, Engine::Vector2 &screen) {
        const float w = p.x * vp.m[0][3] + p.y * vp.m[1][3] + p.z * vp.m[2][3] + vp.m[3][3];
        if (w <= 0.001f) {
            return false;
        }
        const float x = (p.x * vp.m[0][0] + p.y * vp.m[1][0] + p.z * vp.m[2][0] + vp.m[3][0]) / w;
        const float y = (p.x * vp.m[0][1] + p.y * vp.m[1][1] + p.z * vp.m[2][1] + vp.m[3][1]) / w;
        screen = {left + (x + 1) * .5f * width, top + (1 - y) * .5f * height};
        return true;
    };
    Engine::Vector2 center{};
    if (!project(foot, center)) {
        return;
    }
    float minX = center.x, maxX = center.x, minY = center.y, maxY = center.y;
    for (int i = 0; i < 32; ++i) {
        const float angle = i * Engine::Math::kTwoPi / 32;
        Engine::Vector2 point{};
        if (!project({foot.x + .32f * std::cos(angle), foot.y, foot.z + .32f * std::sin(angle)}, point)) {
            return;
        }
        minX = (std::min)(minX, point.x);
        maxX = (std::max)(maxX, point.x);
        minY = (std::min)(minY, point.y);
        maxY = (std::max)(maxY, point.y);
    }
    if (!playerOcclusionMarker_) {
        playerOcclusionMarker_ = Engine::Sprite::Create(
            spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/player-location.png"));
    }
    const float uiScaleX = static_cast<float>(Engine::WinApp::kClientWidth) / Engine::WinApp::kWindowWidth;
    const float uiScaleY = static_cast<float>(Engine::WinApp::kClientHeight) / Engine::WinApp::kWindowHeight;
    playerOcclusionMarker_->SetPosition({minX * uiScaleX, minY * uiScaleY});
    playerOcclusionMarker_->SetSize(
        {(std::max)(maxX - minX, 16.0f) * uiScaleX, (std::max)(maxY - minY, 8.0f) * uiScaleY});
    playerOcclusionMarker_->Update();
    auto *commandList = dxCommon_->GetCommandList();
    const D3D12_VIEWPORT full{
        0, 0, static_cast<float>(Engine::WinApp::kWindowWidth), static_cast<float>(Engine::WinApp::kWindowHeight),
        0, 1};
    const D3D12_RECT clip{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(left + width),
                          static_cast<LONG>(top + height)};
    commandList->RSSetViewports(1, &full);
    commandList->RSSetScissorRects(1, &clip);
    spriteCommon_->PreDraw();
    playerOcclusionMarker_->Draw();
    const D3D12_VIEWPORT scene{left, top, width, height, 0, 1};
    commandList->RSSetViewports(1, &scene);
}
