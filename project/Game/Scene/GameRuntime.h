#pragma once
#include <vector>
#include <memory>
#include <filesystem>
#include <array>
#include <string>
#include <chrono>
struct EditorWorkspaceLayout;

#include "SceneType.h"
#include "GameAdjustments.h"
#include "MenuNavigation.h"
#include "SceneFactory.h"
#include "SceneManager.h"
#include "StarGetPresentation.h"
#include "IslandTurnCameraMotion.h"

#include "WinApp.h"
#include "DirectXCommon.h"
#include "TextureManager.h"
#include "SpriteCommon.h"
#include "Object3dCommon.h"
#include "ParticleManager.h"
#include "Input.h"
#include "Camera.h"
#include "ShadowMap.h"
#include "LightCamera.h"

#include "Object3d.h"
#include "Model.h"
#include "Sprite.h"
#include "Skybox.h"
#include "SkinnedObject.h"

#include "Player.h"
#include "../Player/FootstepEmitter.h"
#include "MapCursor.h"
#include "StageMap.h"
#include "StageRenderer.h"
#include "PlayerBasePosition.h"

#include "GameplayUIManager.h"
#include "BlockInventoryUI.h"

#include "StageSelect.h"

#include "GameplayCameraController.h"
#include "StageEditorController.h"
#include "SkinningEditorController.h"
#include "BlenderRuntimeLevel.h"
#include "StormEffectEditorController.h"
#include "HitEffectEditorView.h"

#include "../Block/BlockInventory.h"
#include "../Block/BubblePickupController.h"
#include "../Block/BlockPlacementController.h"

#include "GameBgmController.h"
#include "RecoveryTransition.h"
#include "StartIntro.h"
#include "../Environment/FogExplorer.h"
#include "GameOver.h"
#include "SceneFadeFlow.h"

#include "PostProcessRenderer.h"
#include "PostEffectShowcaseController.h"
#include "EffectShowcaseController.h"

#include "StageRespawnController.h"
#include "../Environment/WeatherRuntimeController.h"

/// ゲーム全体の更新順序を調整するオーケストレーター。
/// 個別機能の実装と状態はControllerへ委譲し、このクラスは接続と実行順序を担当する。
class GameRuntime {
  public:
    void Initialize();
    void Update();
    void Draw();
    void Finalize();

    bool IsRunning() { return !winApp_->ProcessMessage(); }

    void OnSceneEntered(SceneType sceneType);
    void OnSceneExited(SceneType sceneType);
    void RequestSceneChange(SceneType sceneType);
    void EnterStageSelectFromTitle();
    void SetTitleCloudsEnabled(bool enabled);
    void UpdateTitleDayNightCycle(float elapsedSeconds);
    void SyncTitleCamera(const Engine::Vector3 &position, const Engine::Vector3 &rotation);
    SceneType GetCurrentSceneType() const;

    Engine::Object3dCommon *GetObject3dCommon() const { return object3dCommon_.get(); }
    Engine::Input *GetInput() const { return input_.get(); }
    float GetEnvironmentTimeScale() const { return environmentTimeScale_; }

    void RunTitleScene();
    bool RunStageSelectScene();
    void RunGameClearScene(bool celebrationReady);
    int GetResultPageIndex() const;
    int GetResultMenuSelection() const { return resultMenuSelection_; }
    void SetResultMenuSelection(int selection);
    bool IsResultAnimationVisible();
    void RunDebugViewScene();
    void RunStageEditorScene();
    bool RunGamePlayScene();
    bool HasReachedGoal() const { return isGoalReached_; }
    float GoalCelebrationTime() const { return goalCelebrationTimer_; }
    bool IsDioramaCapture() const { return dioramaCapture_; }
    void PrepareReturnToStageSelect();
    bool RunGamePlayBlockPlaceScene();
    void FinishBlockPlacement();
    void RunSkinningEditorScene(const SceneUpdateContext &context);
    void RunEffectPreviewScene();
    void RunEffectShowcaseScene();
    void RunPostEffectShowcaseScene();

  private:
    // 初期化は基盤 → ワールド状態 → 描画 → UIの順に行う。
    void InitializePlatformSystems();
    void ApplyAdjustments();
    void UpdateExternalAdjustments();
    std::chrono::steady_clock::time_point nextAdjustmentReload_{};
    void VerifyExternalAdjustments();
#ifndef NDEBUG
    void DrawAdjustmentEditor();
#endif
    GameAdjustments adjustments_;
    bool showAdjustmentEditor_ = false;
    void InitializeWorldState();
    void InitializeBlockControllers();
    bool StartComparisonRecording(const Engine::FrameRecorder::Options &options);
    void InitializeWorldGraphics();
    void InitializeInterface();

    // 実行中の画面種別。SceneTypeとゲーム内部の更新分岐を対応付ける。
    enum class AppMode {
        Title,
        StageSelect,
        GameClear,
        DebugView,
        StageEditor,
        GamePlay,
        GamePlayBlockPlace,
        SkinningEditor,
        EffectPreview,
        EffectShowcase,
        PostEffectShowcase,
    };

    using SceneFadePhase = SceneFadeFlow::Phase;

    struct ModeBinding {
        SceneType scene;
        AppMode mode;
    };
    // 通常遷移・配置モードの即時切替・逆変換で、対応関係を重複させない。
    inline static constexpr std::array<ModeBinding, 11> kModeBindings{{
        {SceneType::Title, AppMode::Title},
        {SceneType::StageSelect, AppMode::StageSelect},
        {SceneType::GameClear, AppMode::GameClear},
        {SceneType::DebugView, AppMode::DebugView},
        {SceneType::StageEditor, AppMode::StageEditor},
        {SceneType::GamePlay, AppMode::GamePlay},
        {SceneType::GamePlayBlockPlace, AppMode::GamePlayBlockPlace},
        {SceneType::SkinningEditor, AppMode::SkinningEditor},
        {SceneType::EffectPreview, AppMode::EffectPreview},
        {SceneType::EffectShowcase, AppMode::EffectShowcase},
        {SceneType::PostEffectShowcase, AppMode::PostEffectShowcase},
    }};

    struct DebugDrawFlags {
        bool show3DObjects = true;
        bool showSkybox = true;
        bool showSprite = false;
        bool showParticles = true;
        // DebugView の比較対象として、地形は起動直後から表示する。
        bool showTerrain = true;
        bool showCollisionBoxes = false;
    };

    // エンジン基盤。生成と破棄はGameRuntimeLifecycle.cppへ集約している。
    std::unique_ptr<Engine::WinApp> winApp_;
    std::unique_ptr<Engine::DirectXCommon> dxCommon_;
    std::unique_ptr<Engine::Input> input_;
    std::unique_ptr<Engine::SrvManager> srvManager_;
    std::unique_ptr<Engine::TextureManager> textureManager_;
    std::unique_ptr<Engine::SpriteCommon> spriteCommon_;
    std::unique_ptr<Engine::Object3dCommon> object3dCommon_;
    std::unique_ptr<Engine::ParticleManager> particleManager_;

    std::vector<std::unique_ptr<Engine::Object3d>> objectList_;
    std::vector<std::unique_ptr<Engine::Model>> models_;

    // Blenderから読み込んだ通常ゲーム用レベルと、その有効状態。
    BlenderRuntimeLevel blenderRuntimeLevel_;
    std::array<char, 260> blenderLevelPath_{"Resources/Levels/game_level.json"};
    bool blenderStageActive_ = false;
    std::filesystem::file_time_type blenderLevelWriteTime_{};
    std::filesystem::file_time_type pendingBlenderLevelWriteTime_{};
    bool blenderLevelWatchInitialized_ = false;
    bool blenderLevelReloadPending_ = false;
    bool blenderReloadDialogOpen_ = false;
    float blenderLevelChangeStableTime_ = 0.0f;

    std::unique_ptr<Engine::Sprite> sprite_;
    std::unique_ptr<Engine::Camera> camera_;
    std::unique_ptr<StageRenderer> stageRenderer_;
    std::unique_ptr<MapCursor> mapCursor_;
    std::unique_ptr<Player> player_;

    std::unique_ptr<Engine::Model> terrainModel_;
    std::unique_ptr<Engine::Object3d> terrainObject_;
    std::unique_ptr<Engine::Object3d> effectShowcaseGround_;
    std::unique_ptr<Engine::Model> skydomeModel_;
    std::unique_ptr<Engine::Object3d> skydomeObject_;
    std::unique_ptr<Skybox> skybox_;
    uint32_t skyboxTextureHandle_ = 0;
    bool showSkyboxCubemap_ = false;

    std::unique_ptr<Engine::ShadowMap> shadowMap_;
    std::unique_ptr<Engine::LightCamera> lightCamera_;

    // シーン生成と現在シーンの管理。
    SceneFactory sceneFactory_;
    SceneManager *sceneManager_ = nullptr;
    std::unique_ptr<StageSelect> stageSelect_;
    bool initialStageGeometryReady_ = false;

    std::unique_ptr<GameplayUIManager> gameplayUIManager_;
    std::unique_ptr<BlockInventoryUI> blockInventoryUI_;
    std::unique_ptr<Engine::Sprite> tutorialSprite_;
    std::unique_ptr<Engine::Sprite> placementTutorialSprite_;
    std::unique_ptr<Engine::Sprite> inventoryTutorialSprite_;
    std::unique_ptr<Engine::Sprite> controllerTutorialSprite_;
    std::unique_ptr<Engine::Sprite> controllerPlacementTutorialSprite_;
    std::unique_ptr<Engine::Sprite> controllerInventoryTutorialSprite_;

    uint32_t objectiveGuideTexture_ = 0;
    uint32_t stageSelectGuideTexture_ = 0;
    uint32_t stageSelectGuideXboxTexture_ = 0;
    uint32_t clearGuideTexture_ = 0;
    uint32_t clearGuideXboxTexture_ = 0;
    std::unique_ptr<Engine::Sprite> objectiveGuideSprite_;
    std::unique_ptr<Engine::Sprite> stageSelectGuideSprite_;
    std::unique_ptr<Engine::Sprite> stageSelectAccentSprite_;
    std::unique_ptr<Engine::Sprite> stageSelectGuideXboxSprite_;
    std::unique_ptr<Engine::Sprite> clearGuideSprite_;
    std::unique_ptr<Engine::Sprite> clearGuideXboxSprite_;
    std::unique_ptr<Engine::Sprite> pauseKeyboardSprite_;
    std::unique_ptr<Engine::Sprite> pauseXboxSprite_;
    std::unique_ptr<Engine::Sprite> starGetSprite_;
    std::unique_ptr<Engine::Sprite> goalDirectionSprite_;
    std::unique_ptr<Engine::Sprite> menuExitKeyboardSprite_;
    std::unique_ptr<Engine::Sprite> menuExitXboxSprite_;
    std::unique_ptr<Engine::Sprite> sceneFadeSprite_;
    std::unique_ptr<RecoveryTransition> recoveryTransition_;
    std::unique_ptr<StartIntro> startIntro_;
    std::unique_ptr<GameOver> gameOver_;
    void BeginGameOver(bool fall, float fallVelocity = -6.0f);
    bool startIntroPending_ = false;
    bool useRecoveryTransition_ = false;

    // 長期的な状態を持つ機能は専用Controllerへ委譲する。
    GameplayCameraController gameplayCameraController_;
    StageEditorController stageEditorController_;
    SkinningEditorController skinningEditor_;
    Engine::PostProcessRenderer postProcess_;
    PostEffectShowcaseController postEffectShowcaseController_;
    EffectShowcaseController effectShowcaseController_;
    bool skinningEditorInitialized_ = false;
    bool postProcessInitialized_ = false;

    BlockInventory blockInventory_;
    BubblePickupController bubblePickupController_;
    BlockPlacementController blockPlacementController_;
    BlockPlacementController::PlacementSignal::Connection placementEffects_;
    BlockPlacementController::PlacementSignal::Connection placementHud_;

    StageMap stageMap_;
    StageMap backupMap_;
    StageRespawnController stageRespawnController_;

    PlayerBasePosition playerBasePosition_;

    // BGM音源と再生状態はController側が所有する。
    GameBgmController bgmController_;

    // フレームをまたいで保持するランタイム状態。
    AppMode currentMode_ = AppMode::DebugView;
    AppMode prevMode_ = AppMode::DebugView;
    DebugDrawFlags debugFlags_;
    bool isGoalReached_ = false;
    float goalCelebrationTimer_ = 0.0f;
    FootstepEmitter footstepEmitter_;
    StarGetPresentation starGetPresentation_;
    float gameClearTimer_ = 0.0f;
    float gameClearFireworkTimer_ = 0.0f;
    bool gameClearCelebrationStarted_ = false;
    float titleTimer_ = 0.0f;
    float gameplayDayNightTimer_ = 0.0f;
    float environmentTimeScale_ = 4.0f;
    int environmentTimeScaleIndex_ = 2;
    bool gameplayDayNightActive_ = false;
    bool titleDayNightActive_ = false;
    Engine::Vector4 gameplaySkyTint_ = {1.0f, 1.0f, 1.0f, 1.0f};
    std::chrono::steady_clock::time_point objectiveGuideStartedAt_{};
    bool objectiveGuideActive_ = false;
    int shownHarborGuide_ = -1;
    Engine::Vector3 goalGuideTarget_ = {0.0f, 0.0f, 0.0f};
    bool hasGoalGuideTarget_ = false;
    bool isGamePaused_ = false;
    int pauseMenuSelection_ = 0;
    int resultMenuSelection_ = 0;
    bool isGoalBlocked_ = false;
    int placeableBlockCount_ = 0;
    float totalTime_ = 0.0f;
    SceneFadeFlow sceneFade_;
    SceneType pendingSceneType_ = SceneType::DebugView;
    std::chrono::steady_clock::time_point sceneFadeLastUpdate_{};

    bool useFirstPersonCamera_ = false;
    IslandTurnCameraMotion islandTurnCamera_;
    float fpsCameraYaw_ = 0.0f;
    float fpsCameraPitch_ = 0.0f;
    float fpsCameraFov_ = 0.9f;
    float placeRotationY_ = 0.0f;
    bool placeMouseWasDown_ = false;
    float playerGlow_ = 0.0f;
    float playerLightIntensity_ = 4.0f;
    Engine::Vector4 playerLightColor_ = {0.68f, 0.84f, 1.0f, 1.0f};
    float debugObjectEnvironmentCoefficient_ = 0.25f;
    float terrainEnvironmentCoefficient_ = 0.0f;
    float playerEnvironmentCoefficient_ = 0.0f;
    Engine::Vector3 effectPreviewPosition_ = {0.0f, 1.0f, 0.0f};
    float effectPreviewTimer_ = 0.0f;
    float effectPreviewInterval_ = 1.0f;
    bool effectPreviewAutoPlay_ = false;
    bool effectPreviewShowGPUParticleSphere_ = true;
    bool effectPreviewMirrorSlash_ = false;
    bool effectPreviewStormMode_ = false;
    bool effectPresetIncludeInShowcase_ = true;
    bool stormPresetIncludeInShowcase_ = true;
    int effectPreviewBurstCount_ = 1;
    float effectPreviewBurstRadius_ = 0.0f;
    Engine::ParticleManager::HitEffectSettings effectPreviewHitSettings_{};
    std::array<char, 64> effectPresetNameBuffer_{"CinematicFinisher"};
    std::vector<std::string> effectPresetNames_;
    int effectPresetSelectedIndex_ = -1;
    std::string effectPresetStatus_ = "Preset: not loaded";
    std::array<char, 64> stormPresetNameBuffer_{"Tempest Storm"};
    std::vector<std::string> stormPresetNames_;
    std::vector<std::string> stormShowcasePresetNames_;
    int stormPresetSelectedIndex_ = -1;
    std::string stormPresetStatus_ = "Storm preset: default";
    std::string cachedWeatherPresetName_;
    std::string cachedWeatherParticleTexturePath_;
    uint32_t cachedWeatherParticleTexture_ = 0;
    StormEffectEditorController stormEffectEditor_;
    HitEffectEditorView hitEffectEditorView_;
    WeatherRuntimeController weatherRuntimeController_;

    // 以下は責務別cppから呼ばれる内部処理。公開APIには露出させない。
    void UpdateImGui();
    void DrawEditorToolbarImGui(const EditorWorkspaceLayout &layout);
    void DrawEditorNavigationImGui(const EditorWorkspaceLayout &layout);
    void DrawEditorBottomImGui(const EditorWorkspaceLayout &layout);
    void DrawSkinningTimelineImGui();
    void DrawEffectQuickControlsImGui();
    void DrawGameplayStatusImGui();
    void DrawStageQuickGuideImGui();
    void DrawPlacementStatusImGui();
    void DrawEffectShowcaseStatusImGui();
    void DrawPostEffectStatusImGui();
    void UpdateDebugView();
    void UpdateEffectPreview();
    void UpdateEffectShowcase();
    void UpdatePostEffectShowcase();
    void UpdateGameplayPostEffects();
    void EmitEffectPreviewBurst();
    void UpdateGamePlay();
    void UpdateGoalCelebration();
    void RefreshGoalGuideTarget();
    void UpdateGameClear(bool celebrationReady);
    bool UpdateGamePlayBlockPlace();
    void UpdateTitle();
    bool UpdateStageSelect();
    void UpdateSceneTransition();
    void FrameEditorStage();
    void UpdatePauseMenu();
    void RefreshMenuSprites(const std::string &texturePrefix, Engine::Sprite *keyboardSprite,
                            Engine::Sprite *gamepadSprite);
    enum class PauseMenuAction {
        Resume,
        StageSelect,
        Title,
        Count
    };
    void UpdateSceneFade();
    void ApplySceneTypeToMode(SceneType sceneType);
    void ReturnToStageSelect();
    void HandleModeChange();
    void EnsureSkinningEditorInitialized();
    void EnsureTerrainInitialized();
    void EnsurePostProcessInitialized();
    void BeginFrameImGui();
    bool IsGuiCapturingMouse();
    Engine::Vector3 UpdateLightCameraForFrame();
    void UpdateHitEffectShortcut();
    void UpdateSharedCameraControls(bool isGuiCaptured);
    void UpdateBackgroundObjects();
    void UpdateParticleDebugVisibility();
    void UpdateCurrentMode(const Engine::Matrix4x4 &lightVP, bool isGuiCaptured);
    void UpdatePlayerCameraAndTransform(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                        const Engine::Matrix4x4 &lightVP);
    bool IsWindowInactive();
    void UpdateDebugAndEffectObjects(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                     const Engine::Matrix4x4 &lightVP);
    void UpdateStagePresentation(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                 const Engine::Matrix4x4 &lightVP);
    bool ApplyRuntimePlayerSpawn();
    bool LoadBlenderStage(bool beginPlay);
    void UpdateBlenderLevelFileWatch();
    void SyncBlenderLevelWriteTime();
    void UpdateRuntimeLevelObjects(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj,
                                   const Engine::Matrix4x4 &lightVP);
    void DrawRuntimeLevelObjects();
    void DrawRuntimeLevelShadows(const Engine::Matrix4x4 &lightVP);
    bool IsRuntimeLevelVisible() const;
    void UpdateWeatherParticles(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &proj);
    void ApplySceneLighting(const Engine::Vector3 &lightDir);
    void UpdateClearColorForFrame();
    void UpdateGameplayUserInterface();
    void RenderScene();
    void RenderUi();
    void DrawCollisionDebugBoxes();
    void DrawSkyboxForFrame();
    bool IsPlayerHiddenByWall() const;
    bool ShouldShowPlayerOcclusion() const;
    bool showControlHelp_ = false;
    bool rotationTrial_ = false;
    int rotationResultPage_ = 4;
    bool editorPlayTest_ = false;
    int objectiveKeyTotal_ = 0;
    int shownKeyCount_ = -1, shownKeyTotal_ = -1;
    std::unique_ptr<Engine::Sprite> keyProgressSprite_;
    void DrawPlayerOcclusionMarker();
    std::unique_ptr<Engine::Sprite> playerOcclusionMarker_;

    void InitializeCaptureTools();
    void VerifyPlayerMotions();
    void VerifyPlacementKeys();
    void VerifyImGuiInput();
    void VerifyEditorKeys();
    void VerifyBubblePickups();
    void VerifyStageSession();
    void VerifyPlacementCamera();
    void VerifyExpeditionFlow();
    void VerifyMenuNavigation();
    void VerifyCampaignFlow();
    void VerifyKingdomRotation();
    void ConfigureExpeditionCapture(bool expeditionReview, bool placementReview);
    void ConfigureRotationCapture();
    void ConfigureCampaignCapture();
    void VerifyExpeditionPhysics();
    void VerifyMouseInput();
    void VerifyTextureCapacity();
    void UpdateCaptureTools();
    void UpdateExplorationFog();
    void DrawCaptureOverlay();
    void BeginFogTrial();
    void BeginBuildTrial();
    void BeginDiorama();
    void UpdateDioramaCapture();
    void UpdateDioramaDetail(const std::string &shot);
    void UpdateComplexCapture();
    void UpdateComplexRouteCapture();
    bool VerifyComplexParts();
    bool complexChecksPassed_ = false;
    void UpdateBuildTrial();
    void VerifyBuilding();
    bool buildTrial_ = false, buildCapture_ = false, buildAction_ = false;
    bool dioramaCapture_ = false;
    int buildStep_ = 0;
    bool buildReached_ = false;
    int buildStatus_ = 0;
    std::array<std::unique_ptr<Engine::Sprite>, 12> buildLabels_;
    std::chrono::steady_clock::time_point placementFeedbackUntil_{};
    int PlacementStatus(Placement::Reason reason) const;
    std::array<std::unique_ptr<Engine::Sprite>, 2> buildCounts_;
    FogExplorer fogExplorer_;
    bool fogTrial_ = false, showRecorder_ = false;
    bool comparisonActive_ = false, comparisonRecordingStarted_ = false, comparisonScanned_ = false;
    bool trialVerification_ = false, verifyGround_ = false, verifyScan_ = false, verifyPause_ = false,
         verifyLock_ = false, verifyPickup_ = false;
    int verifyFrame_ = 0;
    float verifyCooldown_ = 0;
    int comparisonMode_ = 2;
    std::chrono::steady_clock::time_point comparisonStarted_{}, fogUpdatedAt_{};
    std::array<std::unique_ptr<Engine::Sprite>, 5> fogLabels_;
    std::unique_ptr<Engine::Sprite> scanMeter_;

    void LoadEffectPresetNames();
    bool SaveEffectPreset(const std::string &name);
    bool LoadEffectPreset(const std::string &name);
    void DrawEffectPreviewEditorImGui();
    void DrawStormEffectEditorImGui();
    void DrawEffectShowcaseImGui();
    void DrawPostEffectShowcaseImGui();
    void LoadStormPresetNames();
    bool SaveStormPreset(const std::string &name);
    bool LoadStormPreset(const std::string &name);
    bool IsCurrentEffectStorm() const;

    Engine::Object3d *CreateObject(Engine::Model *model, const Engine::Vector3 &initialPosition);
};
