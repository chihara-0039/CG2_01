#pragma once
#include <vector>
#include <memory>
#include <unordered_map>
#include "StageMap.h"
#include "TerrainMaterialCatalog.h"
#include "PlacementPreviewState.h"
#include "IslandTurnMotion.h"
#include <chrono>
#include <functional>
#include <optional>
#include "Object3d.h"
#include "Object3dCommon.h"
#include "Model.h"
#include "StagePSwitchVisualController.h"
#include <GameplayCameraController.h>

// ゴールの表示状態を番号ではなく意味で要求する。
enum class GoalVisualState {
    Uninitialized = -1,
    Locked,
    Ready,
    Reached
};

class StageRenderer {
  public:
    void ApplyTurnTuning(const IslandTurnTuning &tuning) { turnMotion_.ApplyTuning(tuning); }
    ~StageRenderer();

    void Initialize(Engine::Object3dCommon *object3dCommon);
    void BuildFromStageMap(const StageMap &stageMap);

    void SetBlockScale(const Engine::Vector3 &scale) { blockScale_ = scale; }
    const Engine::Vector3 &GetBlockScale() const { return blockScale_; }
    void SetCamera(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &projection);

    void SetIsEditorMode(bool isEditor) { isEditorMode_ = isEditor; }
    bool GetIsEditorMode() const { return isEditorMode_; }
    size_t GetActiveInstanceCount() const { return activeObjectCount_; }
    // 一括描画対象に個別GPUバッファが残っていないか、実行時検証で数える。
    size_t GetIndividualInstanceBufferCount() const;

    void Update(const StageMap &stageMap, const Engine::Matrix4x4 &lightVP);
    void DrawShadow(const Engine::Matrix4x4 &lightVP);
    void DrawTransparent();
    void Draw();

    void UpdateEffect(const StageMap &stageMap);
    void SetGoalVisual(GoalVisualState state);
    void BeginRegionTurn(const StageMap &map, const RotationRegion &region, bool reverse);
    using TurnFeedback = std::function<void(const Engine::Vector3 &position, const Engine::Vector3 &velocity,
                                            float strength, bool emitStones)>;
    void SetTurnFeedback(TurnFeedback callback) { turnFeedback_ = std::move(callback); }
    void AdvanceRegionTurn(float deltaTime, const Engine::Matrix4x4 &lightVP);
    bool IsTurning() const { return turnMotion_.Active(); }
    float GetTurnProgress() const { return turnMotion_.Progress(); }

    void ApplyPSwitchVisualState(const StageMap &stageMap);

    // 配置プレビュー表示機能
    void SetPlacementPreview(const StageMap &stageMap, const Int3 &cursorIndex, BlockType type, int customId,
                             float rotationY, int validity = 0);
    void ClearPlacementPreview();

    void Clear();

    // ON/OFFブロックとスイッチの視覚状態をステージマップに基づいて更新する
    void ApplyOnOffVisualState(const StageMap &stageMap);

  private:
    void BuildCloudVisuals(const StageMap &stageMap);
    void BuildCellVisuals(const StageMap &stageMap);

    struct TurningObject {
        Engine::Object3d *object;
        Engine::Transform target;
    };
    std::vector<TurningObject> turningObjects_;
    IslandTurnMotion turnMotion_;
    static constexpr size_t kTurnFeedbackPhaseCount = 4;
    // 発生位置と落石の有無を一組で保持する。配列の並び順には依存しない。
    struct TurnEmitter {
        Engine::Vector3 position;
        bool emitStones;
    };
    Engine::Model *ResolveTerrainModel(const StageMap &map, const MapCell &cell, const Int3 &position) const;
    void PrepareTurnEmitters(const StageMap &map, const RotationRegion &region);
    void UpdateTurnFeedback(float deltaTime);
    void EmitTurnFeedback(float strength);
    std::vector<TurnEmitter> turnEmitters_;
    TurnFeedback turnFeedback_;
    float turnEffectsTime_ = 0;
    size_t turnEffectPhase_ = 0;
    bool turnReverse_ = false;
    Engine::Vector3 turnPivot_{};
    std::chrono::steady_clock::time_point turnUpdated_{};
    Engine::Object3dCommon *object3dCommon_ = nullptr;

    std::array<std::unique_ptr<Engine::Model>, TerrainMaterials::kCatalog.size()> terrainMaterialModels_;
    std::unique_ptr<Engine::Model> groundModel_;
    std::unique_ptr<Engine::Model> dioramaGrass_, dioramaStone_, dioramaBridge_, dioramaCloud_;
    std::unique_ptr<Engine::Model> wallModel_;
    std::unique_ptr<Engine::Model> rotationPedestalModel_;
    std::unique_ptr<Engine::Model> bubbleModel_;
    std::unique_ptr<Engine::Model> goalModel_;
    std::unique_ptr<Engine::Model> ladderModel_;
    std::unique_ptr<Engine::Model> doorModel_;
    std::unique_ptr<Engine::Model> pSwichModel_;
    std::unique_ptr<Engine::Model> pBlockOnModel_;
    std::unique_ptr<Engine::Model> crumbleModel_;
    std::unique_ptr<Engine::Model> iceBlockModel_;
    std::unique_ptr<Engine::Model> movingFloorModel_;
    std::unique_ptr<Engine::Model> keyModel_;
    std::unique_ptr<Engine::Model> keyBlockModel_;
    // 中間地点
    std::unique_ptr<Engine::Model> checkpointModel_;
    std::unique_ptr<Engine::Model> spikeModel_;
    // ONOFFブロックとスイッチ
    std::unique_ptr<Engine::Model> onBlockModel_;
    std::unique_ptr<Engine::Model> offBlockModel_;
    std::unique_ptr<Engine::Model> onOffSwichModel_;

    struct CloudInstance {
        std::vector<std::unique_ptr<Engine::Object3d>> objects; // 雲を構成する球体オブジェクトのリスト
        Engine::Vector3 basePosition;                           // 基準位置
        Engine::Vector3 speed;                                  // 流れる速度
        float floatTimer;                               // フワフワ動くための個別タイマー
        float floatSpeed;                               // フワフワ速度
        std::vector<Engine::Vector3> localOffsets;      // 基準位置からの相対座標
        std::vector<Engine::Vector3> localScales;       // 各球体のスケール
    };
    std::vector<CloudInstance> clouds_;
    std::unique_ptr<Engine::Model> collectibleKeyModel_;
    std::vector<Engine::Object3d *> goalObjects_;
    GoalVisualState goalVisual_ = GoalVisualState::Uninitialized;
    int cloudWidth_ = 0, cloudHeight_ = 0, cloudDepth_ = 0;
    std::vector<std::unique_ptr<Engine::Object3d>> objects_;
    size_t activeObjectCount_ = 0;
    std::vector<std::pair<BlockType, Engine::Object3d *>> onOffVisualObjects_;
    bool onOffVisualInitialized_ = false;
    bool lastOnOffVisualState_ = true;
    bool legacyStageScan_ = false;                          // 計測時だけ旧実装と比較する。
    std::vector<std::unique_ptr<Engine::Object3d>> previewObjects_; // 半透明プレビュー用オブジェクト
    Engine::Vector3 blockScale_{1.0f, 1.0f, 1.0f};

  private:
    Engine::Object3d *CreateStageObject(Engine::Model *model, const Engine::Vector3 &position,
                                        const Engine::Vector3 &scale, const Engine::Vector3 &rotation,
                                        BlockType type = BlockType::None);
    void ApplyPartTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object);
    void ApplyBubbleTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object);
    void ApplySwitchTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object);
    void ApplyKeyTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object);

    // 動く足場とマップ上のセル位置を紐付ける構造体
    struct MovingFloorInstance {
        Engine::Object3d *object = nullptr; // 3Dオブジェクトへのポインタ
        Int3 cellIndex;             // StageMap上での [x, y, z] の位置
    };

    // ステージ内のすべての動く足場を管理するリスト
    std::vector<MovingFloorInstance> movingFloorInstances_;

    // 時間差ブロックの描画対象。
    struct CrumblingFloorInstance {
        Engine::Object3d *object = nullptr; // 3Dオブジェクトへのポインタ
        Int3 cellIndex;             // StageMap上での [x, y, z] 位置
    };
    std::vector<CrumblingFloorInstance> crumblingFloorInstances_; // 崩れる足場の管理リスト
    // ステージ内のすべての敵キャラクターを管理するリスト
    struct EnemyInstance {
        Engine::Object3d *object = nullptr; // 3Dオブジェクトへのポインタ
        Int3 cellIndex;             // StageMap上での [x, y, z] の位置
    };
    std::vector<EnemyInstance> enemyInstances_;

    std::vector<StagePSwitchVisualObject> pSwitchObjects_;
    std::vector<StagePSwitchVisualObject> pBlockObjects_;

    // 壁のオブジェクトを管理するリスト
    std::vector<Engine::Object3d *> wallObjects_;
    struct TimedBlockInstance {
        Engine::Object3d *object = nullptr;
        Int3 cellIndex;
    };
    std::vector<TimedBlockInstance> timedBlockInstances_;

    bool isEditorMode_ = false;

  private:
    // インスタンシング描画用のデータ構造
    struct InstanceData {
        Engine::Matrix4x4 world;
        Engine::Vector4 color;
        float shininess;
        float metallic;
        float emissive;
        float padding[3];
    };

    // インスタンシング描画用の定数バッファ構造体 (View/Projection)
    struct ViewProjectionMatrix {
        Engine::Matrix4x4 viewProjection;
        Engine::Matrix4x4 lightViewProjection;
    };

    // インスタンシング用の定数バッファ (View/Projection)
    Microsoft::WRL::ComPtr<ID3D12Resource> viewProjectionResource_;
    ViewProjectionMatrix *viewProjectionData_ = nullptr;

    // モデルごとの StructuredBuffer 管理用
    struct InstancedBufferInfo {
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
        UINT maxInstances = 0;
    };
    std::unordered_map<Engine::Model *, InstancedBufferInfo> instancedBuffers_;
    std::unordered_map<Engine::Model *, InstancedBufferInfo> previewInstancedBuffers_;
    std::unordered_map<Engine::Model *, InstancedBufferInfo> transparentInstancedBuffers_;
    std::optional<PlacementPreviewState> previewState_;
    bool legacyPreviewAllocation_ = false;

    // 最後に使用されたライトのViewProjection行列 (メンバ変数に保存)
    Engine::Matrix4x4 lastLightVP_{};

    // StructuredBuffer を動的に生成・取得するヘルパー
    ID3D12Resource *GetOrCreateInstancedBuffer(Engine::Model *model, UINT numInstances, bool preview = false,
                                               bool transparent = false);

    // --- 高速インスタンシング描画用グループ管理構造とメソッド ---
  public:
    // インスタンス描画用のオブジェクト情報を保持する構造体
    struct RenderInstance {
        Engine::Object3d *object = nullptr;
        size_t index = 0; // objects_ または previewObjects_ 内のインデックス
    };

    // モデルごとにインスタンシング描画用のグループを管理する構造体
    struct RenderGroup {
        Engine::Model *model = nullptr;
        std::vector<RenderInstance> instances;
        std::vector<InstanceData> instanceData;
        Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
        UINT maxInstances = 0;
        bool isDirty = true;
    };

  private:
    // インスタンシング描画用のグループリスト
    std::vector<RenderGroup> renderGroups_;
    std::vector<RenderGroup> previewRenderGroups_;
    // オブジェクトの生ポインタから、renderGroups_ 内の [グループインデックス, インスタンスインデックス] を高速に引くためのマップ
    std::unordered_map<Engine::Object3d *, std::pair<size_t, size_t>> objectToInstanceMap_;

    static void UploadInstanceGroup(RenderGroup &group, UINT count);
    void BuildRenderGroups();
    void BuildPreviewRenderGroups();
    void MarkDirty(Engine::Object3d *obj);

    std::vector<RenderGroup> transparentRenderGroups_;

    void RebuildTransparencyGroups();

  public:
    // 壁の透過処理
    void UpdateWallTransparency(const Engine::Vector3 &cameraPos, const Engine::Vector3 &playerPos,
                                bool enableTransparency, float transparencyAlpha, int currentStageIndex);
    //雲の透過
    void UpdateCloudTransparency(const Engine::Vector3 &cameraPos, const Engine::Vector3 &playerPos);
};
