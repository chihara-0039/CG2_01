// アプリケーション資源の生成・破棄と、外部レベルの寿命を管理する。
#include "MathConstants.h"
#include "GameRuntime.h"
#include "LifecycleTrace.h"
#include "../Environment/WeatherPresetManager.h"
#include "ModelManager.h"
#include "externals/imgui/imgui.h"
#include <filesystem>
#include <memory>

// 依存する資源の順序を固定し、初期化の各段階を一か所で組み立てる。
void GameRuntime::Initialize() {
    adjustments_.Load();
    InitializePlatformSystems();
    InitializeWorldState();
    InitializeWorldGraphics();
    InitializeInterface();
    gameplayCameraController_.Initialize();
    ApplyAdjustments();
    stageEditorController_.Initialize();

    sceneManager_ = SceneManager::GetInstance();
    sceneManager_->Initialize(&sceneFactory_, GetCurrentSceneType(), *this);
    Engine::LifecycleTrace::Mark("startup-scenes");
    InitializeCaptureTools();
#ifndef NDEBUG
    wchar_t openEditor[2]{};
    if (GetEnvironmentVariableW(L"CG2_OPEN_EDITOR", openEditor, 2) == 1 && openEditor[0] == L'1') {
        char rotationEditor[16]{};
        GetEnvironmentVariableA("CG2_ROTATION_COURSE", rotationEditor, sizeof(rotationEditor));
        const std::string course(rotationEditor);
        if (course == "citadel" || course == "harbor" || course == "bridge" || course == "relay" || course == "rain" ||
            course == "snow" || course == "kingdom") {
            rotationTrial_ = true;
            rotationResultPage_ = course == "citadel" ? 7 : course == "kingdom" ? 1 : course == "harbor" ? 0 : course == "rain" ? 2 :
                                  course == "snow" ? 3 : course == "bridge" ? 5 : 6;
            stageMap_.LoadFromFile("Resources/Stages/" + std::string(course == "citadel"  ? "rotationCitadel.txt"
                                                                     : course == "kingdom" ? "rotationKingdom.txt"
                                                                     : course == "harbor" ? "rotationHarbor.txt"
                                                                     : course == "rain" ? "rainwaterSanctuary.txt"
                                                                     : course == "snow" ? "snowlightSummit.txt"
                                                                     : course == "bridge" ? "rotationBridge.txt"
                                                                                          : "rotationRelay.txt"));
            stageRenderer_->BuildFromStageMap(stageMap_);
            backupMap_ = stageMap_;
            stageEditorController_.ResetPlayerToStartCell(stageMap_, player_.get());
        }
        RequestSceneChange(SceneType::StageEditor);
    }
#endif
}

// 描画・入力・素材管理と、粒子の基盤を順に準備する。
void GameRuntime::InitializePlatformSystems() {

    // Storm編集用のプリセット一覧は、UIが開かれる前にControllerへ読み込ませる。
    stormEffectEditor_.Initialize();
    WeatherPresetManager::GetInstance().LoadPresets();
    LoadEffectPresetNames();

    Engine::LifecycleTrace::Mark("startup-presets");
    winApp_ = std::make_unique<Engine::WinApp>();
    winApp_->Initialize();

    dxCommon_ = std::make_unique<Engine::DirectXCommon>();
    dxCommon_->Initialize(winApp_.get());

    Engine::LifecycleTrace::Mark("startup-dx");
    input_ = std::make_unique<Engine::Input>();
    input_->Initialize(winApp_.get());

    srvManager_ = std::make_unique<Engine::SrvManager>();
    srvManager_->Initialize(dxCommon_.get(), Engine::SrvManager::kMaxSRVCount);

    textureManager_ = std::make_unique<Engine::TextureManager>();
    textureManager_->Initialize(dxCommon_.get(), srvManager_.get());

    spriteCommon_ = std::make_unique<Engine::SpriteCommon>();
    spriteCommon_->SetTextureManager(textureManager_.get());
    spriteCommon_->Initialize(dxCommon_.get());

    object3dCommon_ = std::make_unique<Engine::Object3dCommon>();
    object3dCommon_->SetTextureManager(textureManager_.get());
    object3dCommon_->Initialize(dxCommon_.get());

    Engine::LifecycleTrace::Mark("startup-draw-pipelines");
    particleManager_ = std::make_unique<Engine::ParticleManager>();
    particleManager_->Initialize(dxCommon_.get(), textureManager_.get());

    Engine::LifecycleTrace::Mark("startup-particles");
}

// モデル、プレイヤー、カメラと初期ステージの状態を準備する。
void GameRuntime::InitializeWorldState() {
    stageSelect_ = std::make_unique<StageSelect>();
    stageSelect_->Initialize(object3dCommon_.get(), input_.get(), 0, false);

    Engine::LifecycleTrace::Mark("startup-previews");
    models_.push_back(std::unique_ptr<Engine::Model>(
        Engine::Model::CreateFromOBJ(dxCommon_.get(), "Resources/Models/block", "block.obj", textureManager_.get())));
    models_.push_back(std::unique_ptr<Engine::Model>(
        Engine::Model::CreateFromOBJ(dxCommon_.get(), "Resources/Models/axis", "axis.obj", textureManager_.get())));
    models_.push_back(std::unique_ptr<Engine::Model>(
        Engine::Model::CreateFromOBJ(dxCommon_.get(), "Resources/Models/player", "player.obj", textureManager_.get())));

    blenderRuntimeLevel_.Initialize(object3dCommon_.get(), dxCommon_.get(), textureManager_.get());
    const char *runtimeLevelPath = std::filesystem::exists("Resources/Levels/game_level.json")
                                       ? "Resources/Levels/game_level.json"
                                       : "Resources/Levels/sample_level.json";
    strncpy_s(blenderLevelPath_.data(), blenderLevelPath_.size(), runtimeLevelPath, _TRUNCATE);
    // 外部レベルはエディターの読込操作で読み、タイトル用に先読みしない。

    Engine::Object3d *debugFloor = CreateObject(models_[0].get(), {-25.0f, 0.0f, 0.0f});
    debugFloor->SetScale({10.0f, 1.0f, 10.0f});
    debugFloor->SetEnvironmentCoefficient(debugObjectEnvironmentCoefficient_);

    Engine::Object3d *debugAxisA = CreateObject(models_[1].get(), {-23.0f, 0.0f, 0.0f});
    debugAxisA->SetEnvironmentCoefficient(debugObjectEnvironmentCoefficient_);

    Engine::Object3d *debugAxisB = CreateObject(models_[1].get(), {-27.0f, 0.0f, 0.0f});
    debugAxisB->SetEnvironmentCoefficient(debugObjectEnvironmentCoefficient_);

    uint32_t texHandle = textureManager_->LoadTexture("Resources/Models/axis/uvChecker.png");
    sprite_ = Engine::Sprite::Create(spriteCommon_.get(), texHandle);

    Engine::LifecycleTrace::Mark("startup-debug-level");
    bgmController_.Initialize();

    player_ = std::make_unique<Player>();
    const std::string explorerPath = "Resources/Models/Explorer/explorer.gltf";
    const std::string playerWalkGltfPath =
        std::filesystem::exists(explorerPath) ? explorerPath : "Resources/Models/Work/human/walk.gltf";
    if (std::filesystem::exists(playerWalkGltfPath)) {
        player_->InitializeWithSkinnedGltf(object3dCommon_.get(), dxCommon_.get(), playerWalkGltfPath,
                                           textureManager_.get());
    } else {
        player_->Initialize(object3dCommon_.get(), models_[2].get());
    }
    player_->SetPosition({0.0f, 1.5f, 0.0f});
    player_->SetExternalCollisionBoxes(nullptr);

    Engine::LifecycleTrace::Mark("startup-player-audio");
    camera_ = std::make_unique<Engine::Camera>();
#ifndef NDEBUG
    camera_->SetAspectRatio(1280.0f / 720.0f);
#endif

    stageMap_.Initialize(100, 100, 100);

#ifdef DEVELOPMENT
    currentMode_ = AppMode::Title;
    // 確認用の DebugView では、従来のデバッグオブジェクトと地形を最初から表示する。
    debugFlags_.show3DObjects = true;
    debugFlags_.showTerrain = true;
    debugFlags_.showSkybox = true;
    postProcess_.SetEnabled(false);
    if (std::filesystem::exists("Resources/Stages/stage1.txt")) {
        stageMap_.LoadFromFile("Resources/Stages/stage1.txt");
        playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
    }
#else
    currentMode_ = AppMode::Title;
    debugFlags_.showSkybox = true;
    postProcess_.SetEnabled(false);
    if (std::filesystem::exists("Resources/Stages/stage01.txt")) {
        stageMap_.LoadFromFile("Resources/Stages/stage01.txt");
        playerBasePosition_.ApplyFromStageMap(stageMap_, player_.get());
    }
#endif
    // 起動時はグリッドステージを表示するため、Level Editor用のSpawnで
    // PlayerStartを上書きしない。Blenderステージ開始時だけ適用する。

    if (currentMode_ == AppMode::EffectShowcase) {
        effectShowcaseController_.Reset();
        effectPreviewShowGPUParticleSphere_ = false;
    }

    Engine::LifecycleTrace::Mark("startup-stage-data");
}

// 空・影・地形描画と、操作成功時の通知先を接続する。
void GameRuntime::InitializeWorldGraphics() {
    skydomeModel_ = std::unique_ptr<Engine::Model>(Engine::Model::CreateFromOBJ(
        dxCommon_.get(), "Resources/Models/skydome", "skydome.obj", textureManager_.get()));
    skydomeObject_ = Engine::Object3d::Create(object3dCommon_.get(), skydomeModel_.get());
    skydomeObject_->SetEnableLighting(false);
    skydomeObject_->SetScale({90.0f, 90.0f, 90.0f});

    skyboxTextureHandle_ = textureManager_->LoadTexture("Resources/dds/rostock_laage_airport_4k.dds");
    object3dCommon_->SetEnvironmentTextureHandle(skyboxTextureHandle_);
    skybox_ = std::make_unique<Skybox>();
    skybox_->Initialize(object3dCommon_.get(), skyboxTextureHandle_);
    skybox_->SetScale({50.0f, 50.0f, 50.0f});

    Engine::LifecycleTrace::Mark("startup-sky");
    stageRenderer_ = std::make_unique<StageRenderer>();
    stageRenderer_->Initialize(object3dCommon_.get());
    // 回廊の動きに合わせた発生通知を、共通パーティクル管理へ接続する。
    stageRenderer_->SetTurnFeedback(
        [this](const Engine::Vector3 &position, const Engine::Vector3 &velocity, float strength, bool emitStones) {
            if (particleManager_) {
                particleManager_->EmitStoneDebris(position, velocity, strength, emitStones);
            }
        });
    stageRenderer_->SetBlockScale({1.0f, 1.0f, 1.0f});
    // タイトルでは初期ステージの描画オブジェクトを作らず、使用する画面まで待つ。

    Engine::LifecycleTrace::Mark("startup-stage-renderer");
    mapCursor_ = std::make_unique<MapCursor>();
    mapCursor_->Initialize(object3dCommon_.get());
    mapCursor_->SetIndex({0, 0, 0}, stageMap_);
    mapCursor_->SetScale({0.9f, 0.9f, 0.9f});

    shadowMap_ = std::make_unique<Engine::ShadowMap>();
    shadowMap_->Initialize(dxCommon_.get(), textureManager_.get());

    lightCamera_ = std::make_unique<Engine::LightCamera>();
    lightCamera_->Initialize();

    InitializeBlockControllers();
    // 操作が成功した地点から光を出す。取消・回収は主人公の道具袋へ吸い込む。
    placementEffects_ =
        blockPlacementController_.ObservePlacement([this](const BlockPlacementController::PlacementEvent &event) {
            const auto &position = event.position;
            const bool undo = event.undo;
            if (particleManager_ && player_) {
                auto target = player_->GetPosition();
                target.y += .8f;
                particleManager_->EmitAdventureEffect(undo ? Engine::ParticleManager::AdventureEffect::Undo
                                                           : Engine::ParticleManager::AdventureEffect::Place,
                                                      position, target);
            }
        });
    // UIとエフェクトを独立したObserverとして登録する。
    placementHud_ =
        blockPlacementController_.ObservePlacement([this](const BlockPlacementController::PlacementEvent &event) {
            buildStatus_ = event.undo ? 4 : 3;
            placementFeedbackUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        });
    bubblePickupController_.SetCollectCallback([this](const Engine::Vector3 &position) {
        if (particleManager_ && player_) {
            auto target = player_->GetPosition();
            target.y += .8f;
            particleManager_->EmitAdventureEffect(Engine::ParticleManager::AdventureEffect::Collect, position, target);
        }
    });

    gameplayUIManager_ = std::make_unique<GameplayUIManager>();
    gameplayUIManager_->Initialize(dxCommon_.get(), textureManager_.get(), spriteCommon_.get(), object3dCommon_.get());
}

// 操作案内・インベントリ・開始と失敗の演出を準備する。
void GameRuntime::InitializeInterface() {
    blockInventory_.Initialize(0);

    blockInventoryUI_ = std::make_unique<BlockInventoryUI>();
    blockInventoryUI_->Initialize(dxCommon_.get(), spriteCommon_.get(), textureManager_.get(), &blockInventory_);

    Engine::LifecycleTrace::Mark("startup-gameplay-ui");
    tutorialSprite_ =
        Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/play.png"));
    tutorialSprite_->SetPosition({24, 651});
    tutorialSprite_->SetSize({1000, 40});

    placementTutorialSprite_ =
        Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/place.png"));
    placementTutorialSprite_->SetPosition({24, 651});
    placementTutorialSprite_->SetSize({1200, 44});

    inventoryTutorialSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/inventory-help.png"));
    inventoryTutorialSprite_->SetPosition({20, 20});
    inventoryTutorialSprite_->SetSize({1000, 120});

    controllerTutorialSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/play-pad.png"));
    controllerTutorialSprite_->SetPosition({24, 651});
    controllerTutorialSprite_->SetSize({1000, 40});

    controllerPlacementTutorialSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/place-pad.png"));
    controllerPlacementTutorialSprite_->SetPosition({24, 651});
    controllerPlacementTutorialSprite_->SetSize({1200, 44});

    controllerInventoryTutorialSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/inventory-help-pad.png"));
    controllerInventoryTutorialSprite_->SetPosition({20, 20});
    controllerInventoryTutorialSprite_->SetSize({1000, 120});

    // ゲーム開始時の目的と、ステージ選択時の操作をSpriteで案内する。
    objectiveGuideTexture_ = textureManager_->LoadTexture("Resources/UI/adventure/objective.png");
    objectiveGuideSprite_ = Engine::Sprite::Create(spriteCommon_.get(), objectiveGuideTexture_);
    objectiveGuideSprite_->SetPosition({320.0f, 165.0f});
    objectiveGuideSprite_->SetSize({640.0f, 72.0f});
    keyProgressSprite_ = Engine::Sprite::Create(spriteCommon_.get(),
                                                textureManager_->LoadTexture("Resources/UI/adventure/keys-0-0.png"));
    keyProgressSprite_->SetPosition({24, 24});
    keyProgressSprite_->SetSize({244, 76});

    // 選択中の島を、軽く弾む金色の星で示す。
    stageSelectAccentSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/selection-star.png"));
    stageSelectAccentSprite_->SetAnchorPoint({.5f, .5f});
    stageSelectAccentSprite_->SetSize({40, 40});
    stageSelectAccentSprite_->SetPosition({28, 258});
    stageSelectAccentSprite_->Update();

    stageSelectGuideTexture_ = textureManager_->LoadTexture("Resources/UI/adventure/select-0.png");
    stageSelectGuideSprite_ = Engine::Sprite::Create(spriteCommon_.get(), stageSelectGuideTexture_);
    stageSelectGuideSprite_->SetPosition({0, 0});
    stageSelectGuideSprite_->SetSize({1280, 720});

    stageSelectGuideXboxTexture_ = textureManager_->LoadTexture("Resources/UI/adventure/select-0-pad.png");
    stageSelectGuideXboxSprite_ = Engine::Sprite::Create(spriteCommon_.get(), stageSelectGuideXboxTexture_);
    stageSelectGuideXboxSprite_->SetPosition({0, 0});
    stageSelectGuideXboxSprite_->SetSize({1280, 720});

    // ゴール到達後にステージ選択へ戻る操作を案内する。
    clearGuideTexture_ = textureManager_->LoadTexture("Resources/Models/Journal/guide.png");
    clearGuideSprite_ = Engine::Sprite::Create(spriteCommon_.get(), clearGuideTexture_);
    clearGuideSprite_->SetPosition({0, 0});
    clearGuideSprite_->SetSize({1280, 720});

    clearGuideXboxTexture_ = textureManager_->LoadTexture("Resources/Models/Journal/guide-pad.png");
    clearGuideXboxSprite_ = Engine::Sprite::Create(spriteCommon_.get(), clearGuideXboxTexture_);
    clearGuideXboxSprite_->SetPosition({0, 0});
    clearGuideXboxSprite_->SetSize({1280, 720});

    // ポーズ・リザルトの選択画像は先に読み、操作した瞬間のGPU確保と画像展開を避ける。
    for (int guide = 0; guide < 6; ++guide) {
        const auto prefix = "Resources/UI/campaign/harbor-guide-" + std::to_string(guide);
        textureManager_->LoadTexture(prefix + ".png");
        textureManager_->LoadTexture(prefix + "-pad.png");
    }
    for (int selection = 0; selection < static_cast<int>(PauseMenuAction::Count); ++selection) {
        const auto prefix = "Resources/UI/adventure/pause-" + std::to_string(selection);
        textureManager_->LoadTexture(prefix + ".png");
        textureManager_->LoadTexture(prefix + "-pad.png");
    }
    for (int selection = 0; selection < 2; ++selection) {
        const auto prefix = "Resources/UI/adventure/result-" + std::to_string(selection);
        textureManager_->LoadTexture(prefix + ".png");
        textureManager_->LoadTexture(prefix + "-pad.png");
    }
    pauseKeyboardSprite_ =
        Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/pause.png"));
    pauseKeyboardSprite_->SetPosition({0.0f, 0.0f});
    pauseKeyboardSprite_->SetSize({1280.0f, 720.0f});

    pauseXboxSprite_ = Engine::Sprite::Create(spriteCommon_.get(),
                                              textureManager_->LoadTexture("Resources/UI/adventure/pause-pad.png"));
    pauseXboxSprite_->SetPosition({0.0f, 0.0f});
    pauseXboxSprite_->SetSize({1280.0f, 720.0f});

    starGetSprite_ = Engine::Sprite::Create(spriteCommon_.get(),
                                            textureManager_->LoadTexture("Resources/UI/adventure/star-get.png"));
    starGetSprite_->SetPosition({380.0f, 595.0f});
    starGetSprite_->SetSize({520.0f, 110.0f});

    goalDirectionSprite_ =
        Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/compass.png"));
    goalDirectionSprite_->SetAnchorPoint({0.5f, 0.5f});
    goalDirectionSprite_->SetPosition({1220.0f, 620.0f});
    goalDirectionSprite_->SetSize({42.0f, 42.0f});

    menuExitKeyboardSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/title-controls.png"));
    menuExitKeyboardSprite_->SetPosition({24.0f, 651.0f});
    menuExitKeyboardSprite_->SetSize({1000.0f, 44.0f});

    menuExitXboxSprite_ = Engine::Sprite::Create(
        spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/adventure/title-controls-pad.png"));
    menuExitXboxSprite_->SetPosition({24.0f, 651.0f});
    menuExitXboxSprite_->SetSize({1000.0f, 44.0f});

    // 共通シーン遷移用の全画面暗転。白テクスチャへ黒色を乗算して使用する。
    sceneFadeSprite_ =
        Engine::Sprite::Create(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/inventory/white.png"));
    sceneFadeSprite_->SetPosition({0.0f, 0.0f});
    sceneFadeSprite_->SetSize({1280.0f, 720.0f});
    sceneFadeSprite_->SetColor({0.0f, 0.0f, 0.0f, 0.0f});
    sceneFadeSprite_->Update();

    recoveryTransition_ = std::make_unique<RecoveryTransition>();
    recoveryTransition_->Initialize(spriteCommon_.get());
    gameOver_ = std::make_unique<GameOver>();
    gameOver_->Initialize(spriteCommon_.get(), {textureManager_->LoadTexture("Resources/UI/gameover/title.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/subtitle.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/retry.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/select.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/controls.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/background.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/sigil.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/selection.png"),
                                                textureManager_->LoadTexture("Resources/UI/gameover/sparkle.png")});
    startIntro_ = std::make_unique<StartIntro>();
    startIntro_->Initialize(spriteCommon_.get(), textureManager_->LoadTexture("Resources/UI/arrival_cloud.png"),
                            textureManager_->LoadTexture("Resources/UI/gameover/sparkle.png"), object3dCommon_.get());

    Engine::LifecycleTrace::Mark("startup-menu-ui");
}

// モデルを持つ3Dオブジェクトを作り、初期位置を設定する。
Engine::Object3d *GameRuntime::CreateObject(Engine::Model *model, const Engine::Vector3 &initialPosition) {
    auto createdObject = Engine::Object3d::Create(object3dCommon_.get(), model);
    createdObject->SetPosition(initialPosition);
    createdObject->SetRotation({1.57f, 0.0f, 0.0f});
    Engine::Object3d *createdObjectRawPtr = createdObject.get();
    objectList_.push_back(std::move(createdObject));
    return createdObjectRawPtr;
}

// 外部レベルに開始位置があれば、プレイヤーの復帰地点へ反映する。
bool GameRuntime::ApplyRuntimePlayerSpawn() {
    if (!player_ || !blenderRuntimeLevel_.HasPlayerSpawn()) {
        return false;
    }

    const Engine::Vector3 &spawn = blenderRuntimeLevel_.GetPlayerSpawn();
    player_->SetPosition(spawn);
    player_->SetRespawnPosition(spawn);
    return true;
}

// 外部レベルを読み、開始位置・描画・当たり判定を切り替える。
bool GameRuntime::LoadBlenderStage(bool beginPlay) {
    const std::string levelPath = blenderLevelPath_.data();
    if (!blenderRuntimeLevel_.Load(levelPath)) {
        return false;
    }
    SyncBlenderLevelWriteTime();

    if (beginPlay) {
        blenderStageActive_ = true;

        stageMap_.Clear();
        hasGoalGuideTarget_ = false;
        backupMap_ = stageMap_;
        if (stageRenderer_) {
            stageRenderer_->BuildFromStageMap(stageMap_);
        }

        player_->SetExternalCollisionBoxes(&blenderRuntimeLevel_.GetCollisionBoxes());
        ApplyRuntimePlayerSpawn();
        objectiveGuideStartedAt_ = std::chrono::steady_clock::now();
        objectiveGuideActive_ = true;
        RequestSceneChange(SceneType::GamePlay);
    } else if (currentMode_ == AppMode::StageEditor) {
        // 外部ツールで作成したレベルを、シーン遷移せずステージエディター内へ表示する。
        // 読み込んだBOXコライダーとスポーン地点も同時に反映し、見た目だけでなく
        // 実際のゲーム用レベルとして確認できる状態にする。
        blenderStageActive_ = true;
        player_->SetExternalCollisionBoxes(&blenderRuntimeLevel_.GetCollisionBoxes());
        ApplyRuntimePlayerSpawn();
        camera_->ForceReset(player_->GetPosition(), 18.0f, {0.35f, 0.0f, 0.0f});
    } else if (blenderStageActive_) {
        player_->SetExternalCollisionBoxes(&blenderRuntimeLevel_.GetCollisionBoxes());
    }
    return true;
}

// 外部レベルの更新時刻を記録し、次の変更検出の基準にする。
void GameRuntime::SyncBlenderLevelWriteTime() {
    std::error_code error;
    const std::filesystem::path levelPath(blenderLevelPath_.data());
    if (!std::filesystem::exists(levelPath, error) || error) {
        blenderLevelWatchInitialized_ = false;
        return;
    }

    blenderLevelWriteTime_ = std::filesystem::last_write_time(levelPath, error);
    if (!error) {
        pendingBlenderLevelWriteTime_ = blenderLevelWriteTime_;
        blenderLevelWatchInitialized_ = true;
        blenderLevelReloadPending_ = false;
        blenderLevelChangeStableTime_ = 0.0f;
    }
}

// 外部レベルの更新時刻を監視し、変更時に再読み込みする。
void GameRuntime::UpdateBlenderLevelFileWatch() {
    // エディターから明示的に読み込んだ外部レベルだけを監視する。
    // 初期パスを常時監視すると、F5操作や別ステージ編集中に意図せず混在してしまう。
    if (!blenderStageActive_) {
        return;
    }

    const std::filesystem::path levelPath(blenderLevelPath_.data());
    std::error_code error;
    if (!std::filesystem::exists(levelPath, error) || error) {
        return;
    }

    const auto currentWriteTime = std::filesystem::last_write_time(levelPath, error);
    if (error) {
        return;
    }

    if (!blenderLevelWatchInitialized_) {
        blenderLevelWriteTime_ = currentWriteTime;
        pendingBlenderLevelWriteTime_ = currentWriteTime;
        blenderLevelWatchInitialized_ = true;
        return;
    }

    if (currentWriteTime != blenderLevelWriteTime_) {
        if (!blenderLevelReloadPending_ || currentWriteTime != pendingBlenderLevelWriteTime_) {
            pendingBlenderLevelWriteTime_ = currentWriteTime;
            blenderLevelChangeStableTime_ = 0.0f;
        }
        blenderLevelReloadPending_ = true;
        blenderLevelChangeStableTime_ += Engine::SimulationTime::kFixedDeltaSeconds;
    }

    // BlenderがJSONを書き終える前に開かないよう、更新時刻が安定してから確認を出す。
    if (blenderLevelReloadPending_ && blenderLevelChangeStableTime_ >= 0.5f && !blenderReloadDialogOpen_) {
        ImGui::OpenPopup("Blenderレベルの外部変更");
        blenderReloadDialogOpen_ = true;
    }

    bool keepDialogOpen = true;
    if (ImGui::BeginPopupModal("Blenderレベルの外部変更", &keepDialogOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Blenderレベルファイルの変更を検出しました。");
        ImGui::Text("File: %s", blenderLevelPath_.data());
        ImGui::Separator();
        ImGui::TextUnformatted("変更内容をエンジンへ再読み込みしますか？");

        if (ImGui::Button("再読み込み", ImVec2(150.0f, 0.0f))) {
            const bool runtimeReloaded = LoadBlenderStage(false);
            const bool editorReloaded = currentMode_ != AppMode::SkinningEditor ||
                                        skinningEditor_.ReloadExternalLevel(blenderLevelPath_.data());
            if (runtimeReloaded && editorReloaded) {
                blenderLevelReloadPending_ = false;
            }
            blenderReloadDialogOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("今回は無視", ImVec2(150.0f, 0.0f))) {
            blenderLevelWriteTime_ = pendingBlenderLevelWriteTime_;
            blenderLevelReloadPending_ = false;
            blenderLevelChangeStableTime_ = 0.0f;
            blenderReloadDialogOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (!keepDialogOpen) {
        blenderLevelWriteTime_ = pendingBlenderLevelWriteTime_;
        blenderLevelReloadPending_ = false;
        blenderLevelChangeStableTime_ = 0.0f;
        blenderReloadDialogOpen_ = false;
    }
}

bool GameRuntime::IsRuntimeLevelVisible() const {
    return blenderStageActive_ && (currentMode_ == AppMode::StageEditor || currentMode_ == AppMode::GamePlay ||
                                   currentMode_ == AppMode::GamePlayBlockPlace);
}

// 外部レベルのオブジェクトへ、カメラと光源の変換を渡す。
void GameRuntime::UpdateRuntimeLevelObjects(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                            const Engine::Matrix4x4 &lightVP) {
    if (!IsRuntimeLevelVisible()) {
        return;
    }
    blenderRuntimeLevel_.Update(view, proj, lightVP);
}

// 表示対象の外部レベルのオブジェクトを描画する。
void GameRuntime::DrawRuntimeLevelObjects() {
    if (!IsRuntimeLevelVisible()) {
        return;
    }
    blenderRuntimeLevel_.Draw();
}

// 外部レベルの形状を、影の深度マップへ描画する。
void GameRuntime::DrawRuntimeLevelShadows(const Engine::Matrix4x4 &lightVP) {
    if (!IsRuntimeLevelVisible()) {
        return;
    }
    blenderRuntimeLevel_.DrawShadow(lightVP);
}

// スキニングエディタを、最初に必要になった時だけ初期化する。
void GameRuntime::EnsureSkinningEditorInitialized() {
    if (skinningEditorInitialized_) {
        return;
    }
    skinningEditor_.Initialize(object3dCommon_.get(), dxCommon_.get(), textureManager_.get());
    skinningEditorInitialized_ = true;
}

// 地形表示に必要なリソースを、初回利用時に作成する。
void GameRuntime::EnsureTerrainInitialized() {
    if (terrainObject_) {
        return;
    }

    terrainModel_ = std::unique_ptr<Engine::Model>(Engine::Model::CreateFromOBJ(
        dxCommon_.get(), "Resources/Models/terrain", "terrain.obj", textureManager_.get()));
    terrainObject_ = Engine::Object3d::Create(object3dCommon_.get(), terrainModel_.get());
    terrainObject_->SetPosition({0.0f, 0.0f, 0.0f});
    terrainObject_->SetScale({1.0f, 1.0f, 1.0f});
    terrainObject_->SetRotation({0.0f, 0.0f, 0.0f});
    terrainObject_->SetEnvironmentCoefficient(terrainEnvironmentCoefficient_);
    terrainObject_->SetShininess(0.38f);
    terrainObject_->SetMetallic(0.08f);
}

// ポストエフェクト用の描画先を、初回利用時に作成する。
void GameRuntime::EnsurePostProcessInitialized() {
    if (postProcessInitialized_) {
        return;
    }
    postProcess_.Initialize(dxCommon_.get(), stageMap_.GetClearColor());
    postProcessInitialized_ = true;
}

// ゲーム全体が保持するオブジェクトとリソースを解放する。
void GameRuntime::Finalize() {
    // 保存やGPU資源の解放を待つ前に画面を閉じ、カーソルを通常へ戻す。
    if (winApp_) {
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        ShowWindow(winApp_->GetHwnd(), SW_HIDE);
    }
    Engine::LifecycleTrace::Mark("window-hidden");
    if (dxCommon_) {
        dxCommon_->Recorder().Finish();
    }

    if (dxCommon_) {
        dxCommon_->WaitForGpu();
    }

    Engine::LifecycleTrace::Mark("shutdown-gpu-idle");
    if (sceneManager_) {
        sceneManager_->Finalize(*this);
        sceneManager_ = nullptr;
    }

    Engine::LifecycleTrace::Mark("shutdown-scenes");
    bgmController_.Finalize();
    starGetPresentation_.Finalize();

    Engine::LifecycleTrace::Mark("shutdown-audio");
    dxCommon_->FinalizeImGui();

    Engine::ModelManager::Finalize();
    objectList_.clear();
    models_.clear();

    Engine::LifecycleTrace::Mark("shutdown-models");
    if (gameplayUIManager_) {
        gameplayUIManager_->Finalize();
    }
    gameplayUIManager_.reset();
    if (blockInventoryUI_) {
        blockInventoryUI_->Finalize();
    }
    blockInventoryUI_.reset();

    Engine::LifecycleTrace::Mark("shutdown-ui");
    player_.reset();
    terrainObject_.reset();
    terrainModel_.reset();
    skydomeObject_.reset();
    skydomeModel_.reset();
    sprite_.reset();
    sceneFadeSprite_.reset();
    recoveryTransition_.reset();
    if (gameOver_) {
        gameOver_->Finalize();
    }
    gameOver_.reset();
    if (startIntro_) {
        startIntro_->Finalize();
    }
    startIntro_.reset();
    stageRenderer_.reset();
    mapCursor_.reset();
    camera_.reset();
    shadowMap_.reset();
    lightCamera_.reset();

    Engine::LifecycleTrace::Mark("shutdown-world");
    particleManager_.reset();
    object3dCommon_.reset();
    spriteCommon_.reset();
    Engine::LifecycleTrace::Mark("shutdown-pipelines");
    textureManager_.reset();
    input_.reset();
    Engine::LifecycleTrace::Mark("shutdown-textures-input");
    dxCommon_.reset();
    Engine::LifecycleTrace::Mark("shutdown-dx");
    if (winApp_) {
        winApp_->Finalize();
    }
    winApp_.reset();
}

// ステージ読込・再挑戦・編集テストで共通の、配置と回収の接続手順。
void GameRuntime::InitializeBlockControllers() {
    blockPlacementController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
    bubblePickupController_.Initialize(&stageMap_, stageRenderer_.get(), &blockInventory_);
}
