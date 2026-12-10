#include "StageRenderer.h"
#include "MathConstants.h"
#include "GraphicsHelpers.h"
#include "BlockMaterialCatalog.h"
#include "CellVisualCatalog.h"
#include "SwitchColorCatalog.h"
#include "IslandTurnDustSources.h"
#include "RotationControlVisual.h"
#include <array>
#include "StageWallTransparencyController.h"
#include "StagePlacementPreviewBuilder.h"
#include "StageOnOffVisualController.h"
#include "StageCrumblingFloorEffectUpdater.h"
#include <cassert>
#include <random>
#include <stdexcept>
#include <format>

namespace {
// ステージの指定と互換設定から、箱庭向けの表示方式を使うか判定する。
bool UsesDioramaStyle(const StageMap &map) {
    if (map.GetVisualStyle() == "Miniature") {
        return true;
    }
    if (map.GetVisualStyle() == "Classic") {
        return false;
    }
    const auto *part = map.GetCustomPart(1);
    return part && part->name == "RUIN-BRIDGE";
}
}

// StageRenderer が所有している描画オブジェクトをまとめて解放する。
StageRenderer::~StageRenderer() {
    Clear();
}

// ステージ描画で使うモデルと、インスタンシング用の共通バッファを初期化する。
void StageRenderer::Initialize(Engine::Object3dCommon *object3dCommon) {
    assert(object3dCommon);
    object3dCommon_ = object3dCommon;
    char legacyPreview[2]{};
    legacyPreviewAllocation_ = object3dCommon_->GetDxCommon()->IsPerformanceCaptureActive() &&
                               GetEnvironmentVariableA("CG2_PERF_LEGACY_PREVIEW", legacyPreview, 2) == 1 &&
                               legacyPreview[0] == '1';
    char legacyScan[2]{};
    legacyStageScan_ = object3dCommon_->GetDxCommon()->IsPerformanceCaptureActive() &&
                       GetEnvironmentVariableA("CG2_PERF_LEGACY_STAGE_SCAN", legacyScan, 2) == 1 &&
                       legacyScan[0] == '1';

    // ブロック種別ごとに表示モデルを読み込む。StageMap のセル種別とここでのモデルが対応する。
    groundModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/block", "block.obj",
                                                object3dCommon_->GetTextureManager());

    dioramaCloud_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/DioramaGarden",
                                                 "cloud.obj", object3dCommon_->GetTextureManager());
    collectibleKeyModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/Adventure",
                                                        "key.obj", object3dCommon_->GetTextureManager());
    dioramaGrass_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/DioramaGarden",
                                                 "grass.obj", object3dCommon_->GetTextureManager());
    dioramaStone_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/DioramaGarden",
                                                 "stone.obj", object3dCommon_->GetTextureManager());
    dioramaBridge_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/DioramaGarden",
                                                  "bridge.obj", object3dCommon_->GetTextureManager());
    // 全素材で同じアトラスを共有し、ブロックごとの画像読込を増やさない。
    for (size_t index = 0; index < TerrainMaterials::kCatalog.size(); ++index) {
        terrainMaterialModels_[index] =
            Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/TerrainPalette",
                                         TerrainMaterials::kCatalog[index].file, object3dCommon_->GetTextureManager());
    }
    // 壁モデル。通常壁、Pブロック、ON/OFFブロックなど複数用途で使い回す。
    wallModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall", "wall.obj",
                                              object3dCommon_->GetTextureManager());
    rotationPedestalModel_ =
        Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/RotationPedestal",
                                     "pedestal.obj", object3dCommon_->GetTextureManager());

    // はしごモデル設定
    ladderModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/ladder", "ladder.obj",
                                                object3dCommon_->GetTextureManager());

    // シャボン玉モデル設定
    bubbleModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/soapBubbles",
                                                "soapBubbles.obj", object3dCommon_->GetTextureManager());

    // ゴールモデル設定
    goalModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/star", "star.obj",
                                              object3dCommon_->GetTextureManager());

    // ドアモデル設定
    doorModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/door", "door.obj",
                                              object3dCommon_->GetTextureManager());

    // Pスイッチモデル設定
    pSwichModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/switch", "switch.obj",
                                                object3dCommon_->GetTextureManager());

    // Pブロックモデル設定
    pBlockOnModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall", "wall.obj",
                                                  object3dCommon_->GetTextureManager());

    // 崩れる足場
    crumbleModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/CollapsedBlocks",
                                                 "CollapsedBlocks.obj", object3dCommon_->GetTextureManager());
    // 滑る足場
    iceBlockModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/iceBlock",
                                                  "iceBlock.obj", object3dCommon_->GetTextureManager());
    // 動く足場
    movingFloorModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall",
                                                     "wall.obj", object3dCommon_->GetTextureManager());
    // 鍵モデル設定
    keyModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/key", "key.obj",
                                             object3dCommon_->GetTextureManager());

    // 鍵ブロックモデル設定
    keyBlockModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall", "wall.obj",
                                                  object3dCommon_->GetTextureManager());

    // 中間地点モデル設定
    checkpointModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/midpoint",
                                                    "midpoint.obj", object3dCommon_->GetTextureManager());

    // トゲモデル設定
    spikeModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/spike", "spike.obj",
                                               object3dCommon_->GetTextureManager());

    // ONブロックモデル
    onBlockModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall", "wall.obj",
                                                 object3dCommon_->GetTextureManager());

    //OFFブロックモデル
    offBlockModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/wall", "wall.obj",
                                                  object3dCommon_->GetTextureManager());

    // ONOFFスイッチモデル
    onOffSwichModel_ = Engine::Model::CreateFromOBJ(object3dCommon_->GetDxCommon(), "Resources/Models/switch",
                                                    "switch.obj", object3dCommon_->GetTextureManager());

    // インスタンシング描画時に全インスタンスで共有する ViewProjection 定数バッファを作成する。
    auto heapProps = Engine::GraphicsHelpers::HeapProperties(D3D12_HEAP_TYPE_UPLOAD);
    auto resDesc = Engine::GraphicsHelpers::BufferDescription((sizeof(ViewProjectionMatrix) + 0xff) & ~0xff);

    HRESULT hr = object3dCommon_->GetDxCommon()->GetDevice()->CreateCommittedResource(
        &heapProps, D3D12_HEAP_FLAG_NONE, &resDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
        IID_PPV_ARGS(&viewProjectionResource_));
    assert(SUCCEEDED(hr));
    viewProjectionResource_->Map(0, nullptr, (void **)&viewProjectionData_);
}

// ギミックの時間変化を、描画オブジェクトの位置・色・透明度へ反映する。
void StageRenderer::UpdateEffect(const StageMap &stageMap) {
    if (legacyStageScan_) {
        for (Engine::Object3d *obj : StageCrumblingFloorEffectUpdater::Apply(stageMap, isEditorMode_, objects_)) {
            MarkDirty(obj);
        }
        return;
    }
    // 対象セルだけを参照する。広い空マップを毎フレーム全走査しない。
    for (const auto &instance : crumblingFloorInstances_) {
        const auto *cell = stageMap.GetCell(instance.cellIndex.x, instance.cellIndex.y, instance.cellIndex.z);
        if (cell && cell->type == BlockType::CrumblingFloor) {
            instance.object->SetColor({1.0f, cell->colorG, cell->colorB, cell->opacity});
            MarkDirty(instance.object);
        }
    }
}

// StageMap の全セルを読み取り、描画用 Object3d を再構築する。
// マップの作り直しでは、同じステージの雲の移動状態を保ってから地形を再構築する。
void StageRenderer::BuildFromStageMap(const StageMap &stageMap) {

    // Collecting/placing/turning terrain must not restart the sky's drift or reallocate its meshes.
    std::vector<CloudInstance> preservedClouds;
    if (UsesDioramaStyle(stageMap) && clouds_.size() == 10 && cloudWidth_ == stageMap.GetWidth() &&
        cloudHeight_ == stageMap.GetHeight() && cloudDepth_ == stageMap.GetDepth()) {
        preservedClouds = std::move(clouds_);
    }
    // 既存のオブジェクトがあれば全て削除してから新しいオブジェクトを生成する
    Clear();

    clouds_ = std::move(preservedClouds);
    BuildCloudVisuals(stageMap);
    BuildCellVisuals(stageMap);
    // リビルド後にインスタンス描画グループを再構築する
    RebuildTransparencyGroups();
}

// ステージ周囲の近景の雲を用意する。既存の雲があれば再生成しない。
void StageRenderer::BuildCloudVisuals(const StageMap &stageMap) {
    // ステージ寸法を元に、背景装飾の雲をステージ周辺へ配置する。
    int mapWidth = stageMap.GetWidth();
    int mapHeight = stageMap.GetHeight();
    int mapDepth = stageMap.GetDepth();
    float scaleX = blockScale_.x;
    float scaleY = blockScale_.y;
    float scaleZ = blockScale_.z;

    // 雲の生成を決定論的（再現可能）にするために固定シードの乱数生成器を使用する
    std::mt19937 randomEngine(12345);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
    auto randomFloat = [&randomEngine, &dist01]() { return dist01(randomEngine); };

    // Nearby shaped clouds complement the distant volumetric cloud sea.
    cloudWidth_ = mapWidth;
    cloudHeight_ = mapHeight;
    cloudDepth_ = mapDepth;
    int cloudCount = UsesDioramaStyle(stageMap) && clouds_.empty() ? 10 : 0;
    for (int cloudIndex = 0; cloudIndex < cloudCount; ++cloudIndex) {
        CloudInstance cloud;
        // ランダムな位置 (ステージの少し上空、周囲)
        float randomCloudX = randomFloat() * (mapWidth * scaleX + 80.0f) - 40.0f;
        float randomCloudY = randomFloat() * 6.0f + 3.0f; // 3.0f 〜 9.0f の高さ
        float randomCloudZ = randomFloat() * (mapDepth * scaleZ + 80.0f) - 40.0f;
        cloud.basePosition = {randomCloudX, -12.0f + randomFloat() * 7.0f, randomCloudZ};
        cloud.speed = {.18f + randomFloat() * .55f, 0, .04f + randomFloat() * .12f};

        // フワフワパラメータ
        cloud.floatTimer = randomFloat() * 6.28f;
        cloud.floatSpeed = randomFloat() * 0.3f + 0.1f;

        // 1つの雲を構成する球体数 (3〜5個)
        int partCount = static_cast<int>(randomEngine() % 3) + 3;
        for (int partIndex = 0; partIndex < partCount; ++partIndex) {
            // 中心からのオフセット
            float localOffsetX = randomFloat() * 4.0f - 2.0f;
            float localOffsetY = randomFloat() * 1.5f - 0.75f;
            float localOffsetZ = randomFloat() * 4.0f - 2.0f;
            cloud.localOffsets.push_back({localOffsetX, localOffsetY, localOffsetZ});

            // ランダムスケール
            float s = UsesDioramaStyle(stageMap) ? randomFloat() * 1.1f + 1.0f : randomFloat() * 2.0f + 1.5f;
            cloud.localScales.push_back({s * 1.25f, s * .55f, s * 1.2f}); // 雲らしく少し平べったくする
        }

        // 3Dオブジェクトの作成
        for (int partIndex = 0; partIndex < partCount; ++partIndex) {
            std::unique_ptr<Engine::Object3d> cloudPartObject = Engine::Object3d::Create(
                object3dCommon_, UsesDioramaStyle(stageMap) ? dioramaCloud_.get()
                                                            : bubbleModel_.get()); // 球体モデルを雲のパーツとして使用
            cloudPartObject->SetEnableLighting(true); // ライティングで立体感（ローポリ雲の綺麗な陰影）を出す
            cloudPartObject->SetShininess(0.03f);     // テカらせない
            cloudPartObject->SetMetallic(0.0f);       // テカらせない
            cloudPartObject->SetEnvironmentCoefficient(0.0f);
            cloudPartObject->SetEmissive(0.25f);

            // 初期位置とスケール
            Engine::Vector3 cloudPartPosition = {cloud.basePosition.x + cloud.localOffsets[partIndex].x,
                                                 cloud.basePosition.y + cloud.localOffsets[partIndex].y,
                                                 cloud.basePosition.z + cloud.localOffsets[partIndex].z};
            cloudPartObject->SetPosition(cloudPartPosition);
            cloudPartObject->SetScale(cloud.localScales[partIndex]);

            // 色を完全な白に設定
            cloudPartObject->SetColor({1.0f, 1.0f, 1.0f, 1.0f});

            cloud.objects.push_back(std::move(cloudPartObject));
        }

        clouds_.push_back(std::move(cloud));
    }
}

// セルの種類と編集モードから、表示オブジェクトと更新対象の索引を構築する。
void StageRenderer::BuildCellVisuals(const StageMap &stageMap) {
    // 所有中のモデルと更新先を一度だけ束ね、各セルは定義の番号で参照する。
    const std::array<Engine::Model *, static_cast<size_t>(CellVisuals::ModelSource::Count)> models{
        {nullptr, wallModel_.get(), ladderModel_.get(), bubbleModel_.get(), goalModel_.get(), doorModel_.get(),
         pSwichModel_.get(), pBlockOnModel_.get(), crumbleModel_.get(), iceBlockModel_.get(), movingFloorModel_.get(),
         keyModel_.get(), keyBlockModel_.get(), checkpointModel_.get(), spikeModel_.get(), onOffSwichModel_.get(),
         onBlockModel_.get(), offBlockModel_.get(), collectibleKeyModel_.get()}};
    using Tint = decltype(&StageRenderer::ApplyPartTint);
    static constexpr std::array<Tint, 5> kTints{{nullptr, &StageRenderer::ApplyPartTint,
                                                 &StageRenderer::ApplyBubbleTint, &StageRenderer::ApplySwitchTint,
                                                 &StageRenderer::ApplyKeyTint}};
    using Register = void (*)(StageRenderer &, Engine::Object3d *, const Engine::Vector3 &, const Int3 &);
    static constexpr std::array<Register, 9> kRegistrations{{
        nullptr,
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &) {
            r.wallObjects_.push_back(o);
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &) {
            r.goalObjects_.push_back(o);
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &s, const Int3 &i) {
            r.pSwitchObjects_.push_back({o, s, i});
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &s, const Int3 &i) {
            r.pBlockObjects_.push_back({o, s, i});
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &i) {
            r.timedBlockInstances_.push_back({o, i});
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &i) {
            r.crumblingFloorInstances_.push_back({o, i});
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &i) {
            r.movingFloorInstances_.push_back({o, i});
        },
        [](StageRenderer &r, Engine::Object3d *o, const Engine::Vector3 &, const Int3 &i) {
            r.enemyInstances_.push_back({o, i});
        },
    }};

    // ステージマップの全セルを走査して、ブロックがある場所に対応するモデルのオブジェクトを生成していく
    for (int y = 0; y < stageMap.GetHeight(); y++) {
        // 深さ方向もループして、全てのセルをチェック
        for (int z = 0; z < stageMap.GetDepth(); z++) {
            // 横方向のループ
            for (int x = 0; x < stageMap.GetWidth(); x++) {
                // ステージマップからセルの情報を取得
                const MapCell *cell = stageMap.GetCell(x, y, z);
                // セルが存在しない（範囲外）場合はスキップ
                if (!cell) {
                    // 範囲外のセルは無視
                    continue;
                }

                // セルのタイプが None（空）ならスキップ
                if (cell->type == BlockType::None) {
                    // 空のセルは描画しない
                    continue;
                }

                if (cell->type == BlockType::PlayerStart && !isEditorMode_) {
                    continue;
                }

                // ブロックがあるセルに対して、ブロックの種類に応じたモデルのオブジェクトを生成
                Engine::Vector3 position = {
                    // ステージマップのセルの位置をワールド座標に変換してオブジェクトの位置とする
                    static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};

                // ブロックの種類に応じて、対応するモデルを使ってオブジェクトを生成
                if (RotationControlVisual::UsesPedestal(stageMap, {x, y, z})) {
                    // 色違いの通常壁を巻き込まず、ゲームとエディタに同じ台座を表示する。
                    auto *pedestal = CreateStageObject(rotationPedestalModel_.get(), position, blockScale_,
                                                       {0, cell->rotationY, 0}, cell->type);
                    pedestal->SetShininess(.55f);
                    pedestal->SetMetallic(.1f);
                    pedestal->SetEmissive(.04f);
                    continue;
                }
                const auto *definition = CellVisuals::Get(cell->type);
                if (!definition) {
                    continue;
                }
                auto source = definition->model;
                if (definition->alternate && cell->variant == definition->alternateVariant) {
                    source = *definition->alternate;
                }
                Engine::Model *model = source == CellVisuals::ModelSource::Terrain
                                           ? ResolveTerrainModel(stageMap, *cell, {x, y, z})
                                           : models[static_cast<size_t>(source)];
                const Engine::Vector3 base = definition->relativeScale ? blockScale_ : Engine::Vector3{1, 1, 1};
                const Engine::Vector3 scale{base.x * definition->scale, base.y * definition->scale,
                                            base.z * definition->scale};
                const Engine::Vector3 rotation{0, definition->rotate ? cell->rotationY : 0, 0};
                auto *object =
                    CreateStageObject(model, position, scale, rotation, definition->material.value_or(cell->type));
                if (!object) {
                    continue;
                }
                if (definition->color) {
                    object->SetColor(*definition->color);
                }
                if (const auto tint = kTints[static_cast<size_t>(definition->tint)]) {
                    std::invoke(tint, *this, stageMap, *cell, *object);
                }
                if (const auto record = kRegistrations[static_cast<size_t>(definition->track)]) {
                    record(*this, object, scale, {x, y, z});
                }
            }
        }
    }
}

// 複合パーツの登録色を優先し、旧配置用variantの色も対応表から適用する。
void StageRenderer::ApplyPartTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object) {
    if (cell.variant >= 1 && cell.variant <= 5) {
        if (const auto *part = map.GetCustomPart(cell.variant)) {
            const bool miniatureBridge = cell.type == BlockType::Wall && UsesDioramaStyle(map) && cell.variant == 1 &&
                                         part->name == "RUIN-BRIDGE";
            object.SetColor(miniatureBridge ? Engine::Vector4{1, 1, 1, 1}
                                            : Engine::Vector4{part->colorR, part->colorG, part->colorB, 1});
        }
        return;
    }
    struct VariantColor {
        BlockType type;
        int variant;
        Engine::Vector4 color;
    };
    static constexpr std::array<VariantColor, 2> kColors{
        {{BlockType::Wall, 6, {1, .4f, .4f, 1}}, {BlockType::Ladder, 7, {.4f, 1, .4f, 1}}}};
    for (const auto &entry : kColors) {
        if (entry.type == cell.type && entry.variant == cell.variant) {
            object.SetColor(entry.color);
            return;
        }
    }
}

// シャボン玉はカスタムパーツの色、または中身の種類の色を使う。
void StageRenderer::ApplyBubbleTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object) {
    const int id = UnpackBubbleCustomId(cell.variant);
    if (id >= 1 && id <= StageGrid::kCustomPartCount) {
        if (const auto *part = map.GetCustomPart(id)) {
            object.SetColor({part->colorR, part->colorG, part->colorB, 1});
        }
        return;
    }
    static constexpr std::array<std::pair<BlockType, Engine::Vector4>, 2> kColors{
        {{BlockType::Wall, {1, .5f, .5f, .95f}}, {BlockType::Ladder, {.5f, 1, .5f, .95f}}}};
    Engine::Vector4 color{1, 1, 1, .95f};
    for (const auto &[type, value] : kColors) {
        if (type == UnpackBubbleType(cell.variant)) {
            color = value;
            break;
        }
    }
    object.SetColor(color);
}

// 初回生成にも更新時と同じスイッチ配色を使う。
void StageRenderer::ApplySwitchTint(const StageMap &map, const MapCell &cell, Engine::Object3d &object) {
    if (const auto color = SwitchColors::Get(cell.type, map.IsOnState(), cell.isSolid)) {
        object.SetColor(*color);
    }
}

// 収集鍵と旧ギミック鍵で異なる色・発光だけを選び、設定手順を共有する。
void StageRenderer::ApplyKeyTint(const StageMap &, const MapCell &cell, Engine::Object3d &object) {
    struct Appearance {
        Engine::Vector4 color;
        float emissive;
    };
    static constexpr std::array<Appearance, 2> kColors{{{{.60f, .80f, 1, 1}, .02f}, {{1, .78f, .25f, 1}, .12f}}};
    const auto &appearance = kColors[cell.variant == 1];
    object.SetColor(appearance.color);
    object.SetMetallic(.3f);
    object.SetEmissive(appearance.emissive);
}

// 一括描画対象の個別GPUバッファを数え、不要な確保の再発を検出する。
size_t StageRenderer::GetIndividualInstanceBufferCount() const {
    size_t count = 0;
    for (size_t i = 0; i < activeObjectCount_; ++i) {
        count += objects_[i]->GetTransformationResource() != nullptr;
        count += objects_[i]->GetMaterialResource() != nullptr;
    }
    for (const auto &object : previewObjects_) {
        count += object->GetTransformationResource() != nullptr;
        count += object->GetMaterialResource() != nullptr;
    }
    return count;
}

// 使用中のオブジェクトにだけ、現在のカメラ行列を渡す。
void StageRenderer::SetCamera(const Engine::Matrix4x4 &view, const Engine::Matrix4x4 &projection) {
    // 全てのオブジェクトに対して、カメラのビュー行列とプロジェクション行列を設定する
    for (size_t i = 0; i < activeObjectCount_; ++i) {
        objects_[i]->SetCamera(view, projection);
    }
    for (const auto &obj : previewObjects_) {
        obj->SetCamera(view, projection);
    }
    for (const auto &cloud : clouds_) {
        for (const auto &obj : cloud.objects) {
            obj->SetCamera(view, projection);
        }
    }
}

// 全てのオブジェクトの更新処理を呼び出す
void StageRenderer::Update(const StageMap &stageMap, const Engine::Matrix4x4 &lightVP) {
    lastLightVP_ = lightVP;

    // -------------------------------------------------------------
    // 崩れる足場の毎フレーム演出更新（色・透明度・消去）
    // -------------------------------------------------------------
    for (auto &instance : crumblingFloorInstances_) {
        const MapCell *cell = stageMap.GetCell(instance.cellIndex.x, instance.cellIndex.y, instance.cellIndex.z);
        if (cell && cell->type == BlockType::CrumblingFloor) {

            if (cell->isHidden) {
                // 【完全に消えている時】
                // アルファブレンド（半透明設定）が効かない環境でも、
                // スケールを 0 にすることで確実に画面から「消去」できます！
                instance.object->SetScale({0.0f, 0.0f, 0.0f});
            } else {
                // 【通常表示の時】元のサイズに戻し、タイマーに応じた色と透明度を設定
                instance.object->SetScale(blockScale_);
                instance.object->SetColor({
                    1.0f, cell->colorG, cell->colorB,
                    cell->opacity // ステージマップ側で計算した透明度
                });
            }

            // インスタンシング用の行列更新とDirtyフラグ立て
            instance.object->Update(lightVP);
            MarkDirty(instance.object);
        }
    }

    // ステージマップのセル情報を元に、動く床の位置を更新する
    for (auto &instance : movingFloorInstances_) {
        // ステージマップからセル情報を取得
        const MapCell *cell = stageMap.GetCell(instance.cellIndex.x, instance.cellIndex.y, instance.cellIndex.z);
        // セルが存在し、かつ動く床のセルである場合のみ位置を更新
        if (cell && cell->type == BlockType::MovingFloor) {
            Engine::Vector3 basePosition = {static_cast<float>(instance.cellIndex.x) * blockScale_.x,
                                            static_cast<float>(instance.cellIndex.y) * blockScale_.y,
                                            static_cast<float>(instance.cellIndex.z) * blockScale_.z};

            Engine::Vector3 newPosition = {basePosition.x + (cell->currentOffsetX * blockScale_.x),
                                           basePosition.y + (cell->currentOffsetY * blockScale_.y),
                                           basePosition.z + (cell->currentOffsetZ * blockScale_.z)};

            instance.object->SetPosition(newPosition);
            instance.object->Update(lightVP); // 動く床のみ行列を更新
            // 更新した動く床のインスタンスデータをDirty化
            MarkDirty(instance.object);
        }
    }

    // ステージマップのセル情報を元に、敵の位置を更新する
    for (auto &instance : enemyInstances_) {
        const MapCell *cell = stageMap.GetCell(instance.cellIndex.x, instance.cellIndex.y, instance.cellIndex.z);
        // セルが存在し、かつ敵のセルである場合のみ位置を更新
        if (cell && (cell->type == BlockType::EnemyWalker || cell->type == BlockType::EnemyFlyer ||
                     cell->type == BlockType::EnemyChaser)) {
            Engine::Vector3 basePosition = {static_cast<float>(instance.cellIndex.x) * blockScale_.x,
                                            static_cast<float>(instance.cellIndex.y) * blockScale_.y,
                                            static_cast<float>(instance.cellIndex.z) * blockScale_.z};

            Engine::Vector3 newPosition = {basePosition.x + (cell->currentOffsetX * blockScale_.x),
                                           basePosition.y + (cell->currentOffsetY * blockScale_.y),
                                           basePosition.z + (cell->currentOffsetZ * blockScale_.z)};

            instance.object->SetPosition(newPosition);
            instance.object->Update(lightVP);
            MarkDirty(instance.object);
        }
    }

    // ステージマップのセル情報を元に、時間で消える足場の表示状態を更新する
    for (auto &instance : timedBlockInstances_) {
        const MapCell *cell = stageMap.GetCell(instance.cellIndex.x, instance.cellIndex.y, instance.cellIndex.z);
        if (cell && cell->type == BlockType::TimedBlock) {
            if (cell->isSolid) {
                // アクティブ状態：通常サイズで表示、鮮やかなオレンジ色
                instance.object->SetScale(blockScale_);
                instance.object->SetColor({1.0f, 0.6f, 0.1f, 1.0f});
            } else {
                // 非アクティブ状態：
                if (isEditorMode_) {
                    // エディタモードなら半透明オレンジで表示
                    instance.object->SetScale(blockScale_);
                    instance.object->SetColor({1.0f, 0.6f, 0.1f, 0.3f});
                } else {
                    // プレイモードなら非表示（スケール0）
                    instance.object->SetScale({0.0f, 0.0f, 0.0f});
                }
            }
            instance.object->Update(lightVP);
            MarkDirty(instance.object);
        }
    }

    // 雲の更新
    float dt = Engine::SimulationTime::kFixedDeltaSeconds;
    int mapWidth = stageMap.GetWidth();
    float scaleX = blockScale_.x;
    float rightLimit = mapWidth * scaleX + 50.0f;
    float leftLimit = -50.0f;

    for (auto &cloud : clouds_) {
        // X方向への移動
        cloud.basePosition.x += cloud.speed.x * dt;
        cloud.basePosition.z += cloud.speed.z * dt;
        if (cloud.basePosition.z > stageMap.GetDepth() * blockScale_.z + 40) {
            cloud.basePosition.z = -40;
        }
        if (cloud.basePosition.x > rightLimit) {
            cloud.basePosition.x = leftLimit;
        }

        // Y方向のフワフワ運動
        cloud.floatTimer += cloud.floatSpeed * dt;
        float offsetY = std::sin(cloud.floatTimer) * 0.4f;

        // 各パーツ（球体）の位置を更新
        for (size_t i = 0; i < cloud.objects.size(); ++i) {
            Engine::Vector3 partPos = {cloud.basePosition.x + cloud.localOffsets[i].x,
                                       cloud.basePosition.y + cloud.localOffsets[i].y + offsetY,
                                       cloud.basePosition.z + cloud.localOffsets[i].z};
            cloud.objects[i]->SetPosition(partPos);

            // 雲の色を完全に白に設定 (陰影のみライティングで反映される)
            cloud.objects[i]->SetColor({1.0f, 1.0f, 1.0f, 1.0f});

            cloud.objects[i]->Update(lightVP);
        }
    }

    // ON / OFFブロックの表示を現在の状態へ同期する
    ApplyOnOffVisualState(stageMap);
    if (turnMotion_.Active()) {
        const auto now = std::chrono::steady_clock::now();
        const float delta = std::clamp(std::chrono::duration<float>(now - turnUpdated_).count(), 0.f, .05f);
        turnUpdated_ = now;
        AdvanceRegionTurn(delta, lightVP);
    }
}

// 全てのオブジェクトの影描画処理を呼び出す
void StageRenderer::DrawShadow(const Engine::Matrix4x4 &lightVP) {
    auto commandList = object3dCommon_->GetDxCommon()->GetCommandList();
    if (!commandList) {
        return;
    }

    // インスタンシング用PSOの設定（影パス用）
    commandList->SetPipelineState(object3dCommon_->GetInstancedShadowPipelineState());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 定数バッファの更新 (最初のグループからビュー、プロジェクション行列を取得)
    RenderGroup *firstGroup = nullptr;
    if (!renderGroups_.empty()) {
        firstGroup = &renderGroups_.front();
    } else if (!previewRenderGroups_.empty()) {
        firstGroup = &previewRenderGroups_.front();
    }

    // ビュー行列とプロジェクション行列を取得して定数バッファに設定
    if (firstGroup && !firstGroup->instances.empty() && viewProjectionData_) {
        Engine::Object3d *firstObj = firstGroup->instances.front().object;
        viewProjectionData_->viewProjection =
            Engine::Math::Multiply(firstObj->GetViewMatrix(), firstObj->GetProjectionMatrix());
        viewProjectionData_->lightViewProjection = lightVP;
    }

    // 1: ViewProjection
    commandList->SetGraphicsRootConstantBufferView(1, viewProjectionResource_->GetGPUVirtualAddress());

    // 描画処理を実行するラムダ関数 (Dirtyフラグ制御によるメモリ転送の最小化)
    auto drawGroups = [commandList, this](std::vector<RenderGroup> &groups) {
        for (auto &group : groups) {
            UINT numInstances = static_cast<UINT>(group.instances.size());
            if (numInstances == 0) {
                continue;
            }

            // Dirtyならキャッシュ内容をGPUバッファに転送する
            UploadInstanceGroup(group, numInstances);

            // 5: InstanceBuffer (VS t2)
            commandList->SetGraphicsRootShaderResourceView(5, group.buffer->GetGPUVirtualAddress());

            // 頂点バッファをバインドして一括描画
            group.model->DrawInstanced(commandList, numInstances);
        }
    };

    // 影描画用のグループを描画
    drawGroups(renderGroups_);
    drawGroups(previewRenderGroups_);

    // 元の非インスタンシング影PSOに戻す
    commandList->SetPipelineState(object3dCommon_->GetShadowPipelineState());
}

// 全てのオブジェクトの透明描画処理を呼び出す
void StageRenderer::DrawTransparent() {
    auto commandList = object3dCommon_->GetDxCommon()->GetCommandList();
    if (!commandList) {
        return;
    }

    // インスタンシング用のテクスチャ記述子ヒープの設定
    if (object3dCommon_->GetTextureManager()) {
        ID3D12DescriptorHeap *heaps[] = {object3dCommon_->GetTextureManager()->GetSrvHeap()};
        commandList->SetDescriptorHeaps(1, heaps);
    }

    // インスタンシング用PSOの設定（透明描画用）
    commandList->SetPipelineState(object3dCommon_->GetInstancedAlphaPipelineState());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 定数バッファの更新 (最初のグループからビュー、プロジェクション行列を取得)
    RenderGroup *firstGroup = nullptr;
    if (!renderGroups_.empty()) {
        firstGroup = &renderGroups_.front();
    } else if (!previewRenderGroups_.empty()) {
        firstGroup = &previewRenderGroups_.front();
    }

    // ビュー行列とプロジェクション行列を取得して定数バッファに設定
    if (firstGroup && !firstGroup->instances.empty() && viewProjectionData_) {
        Engine::Object3d *firstObj = firstGroup->instances.front().object;
        viewProjectionData_->viewProjection =
            Engine::Math::Multiply(firstObj->GetViewMatrix(), firstObj->GetProjectionMatrix());
        viewProjectionData_->lightViewProjection = lastLightVP_;
    }

    // 1: ViewProjection (VS b0 にバインド)
    commandList->SetGraphicsRootConstantBufferView(1, viewProjectionResource_->GetGPUVirtualAddress());
    // 2: Light (PS b1 にバインド)
    commandList->SetGraphicsRootConstantBufferView(2, object3dCommon_->GetLightGPUVirtualAddress());

    // 描画処理を実行するラムダ関数 (Dirtyフラグ制御によるメモリ転送の最小化)
    auto drawGroups = [commandList, this](std::vector<RenderGroup> &groups) {
        for (auto &group : groups) {

            // インスタンス数を取得
            UINT numInstances = static_cast<UINT>(group.instances.size());
            if (numInstances == 0) {
                continue;
            }

            // Dirtyならキャッシュ内容をGPUバッファに転送する
            UploadInstanceGroup(group, numInstances);

            // 3: Texture (PS t0)
            if (object3dCommon_->GetTextureManager()) {
                auto gpuHandle = object3dCommon_->GetTextureManager()->GetSrvHandleGPU(group.model->GetTextureHandle());
                commandList->SetGraphicsRootDescriptorTable(3, gpuHandle);
            }

            // 5: InstanceBuffer (VS t2)
            commandList->SetGraphicsRootShaderResourceView(5, group.buffer->GetGPUVirtualAddress());

            // 頂点バッファをバインドして一括描画
            group.model->DrawInstanced(commandList, numInstances);
        }
    };

    // 透明描画用のグループを描画
    drawGroups(transparentRenderGroups_);
    drawGroups(previewRenderGroups_);

    // 元の非インスタンシングPSOに戻す
    commandList->SetPipelineState(object3dCommon_->GetPipelineState());
}

// 全てのオブジェクトの描画処理を呼び出す
void StageRenderer::Draw() {
    auto commandList = object3dCommon_->GetDxCommon()->GetCommandList();
    if (!commandList) {
        return;
    }

    // インスタンシング用のテクスチャ記述子ヒープの設定
    if (object3dCommon_->GetTextureManager()) {
        ID3D12DescriptorHeap *heaps[] = {object3dCommon_->GetTextureManager()->GetSrvHeap()};
        commandList->SetDescriptorHeaps(1, heaps);
    }

    // インスタンシング用PSOの設定
    commandList->SetPipelineState(object3dCommon_->GetInstancedPipelineState());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 定数バッファの更新 (最初のグループからビュー、プロジェクション行列を取得)
    RenderGroup *firstGroup = nullptr;
    if (!renderGroups_.empty()) {
        firstGroup = &renderGroups_.front();
    } else if (!previewRenderGroups_.empty()) {
        firstGroup = &previewRenderGroups_.front();
    }

    if (firstGroup && !firstGroup->instances.empty() && viewProjectionData_) {
        Engine::Object3d *firstObj = firstGroup->instances.front().object;
        viewProjectionData_->viewProjection =
            Engine::Math::Multiply(firstObj->GetViewMatrix(), firstObj->GetProjectionMatrix());
        viewProjectionData_->lightViewProjection = lastLightVP_;
    }

    // 1: ViewProjection (VS b0 にバインド)
    commandList->SetGraphicsRootConstantBufferView(1, viewProjectionResource_->GetGPUVirtualAddress());
    // 2: Light (PS b1 にバインド)
    commandList->SetGraphicsRootConstantBufferView(2, object3dCommon_->GetLightGPUVirtualAddress());

    // 描画処理を実行するラムダ関数 (Dirtyフラグ制御によるメモリ転送の最小化)
    auto drawGroups = [commandList, this](std::vector<RenderGroup> &groups) {
        for (auto &group : groups) {

            UINT numInstances = static_cast<UINT>(group.instances.size());
            if (numInstances == 0) {
                continue;
            }

            // Dirtyならキャッシュ内容をGPUバッファに転送する
            UploadInstanceGroup(group, numInstances);

            // 3: Texture (PS t0)
            if (object3dCommon_->GetTextureManager()) {
                auto gpuHandle = object3dCommon_->GetTextureManager()->GetSrvHandleGPU(group.model->GetTextureHandle());
                commandList->SetGraphicsRootDescriptorTable(3, gpuHandle);
            }

            // 5: InstanceBuffer (VS t2)
            commandList->SetGraphicsRootShaderResourceView(5, group.buffer->GetGPUVirtualAddress());

            // 頂点バッファをバインドして一括描画
            group.model->DrawInstanced(commandList, numInstances);
        }
    };

    // 描画用のグループを描画
    drawGroups(renderGroups_);
    drawGroups(previewRenderGroups_);

    // 元の非インスタンシングPSOに戻す
    commandList->SetPipelineState(object3dCommon_->GetPipelineState());

    // 雲の描画
    for (const auto &cloud : clouds_) {
        for (const auto &obj : cloud.objects) {
            obj->Draw();
        }
    }
}

// 指定したモデルのインスタンス描画用バッファを取得、または必要に応じて作成する
ID3D12Resource *StageRenderer::GetOrCreateInstancedBuffer(Engine::Model *model, UINT numInstances, bool preview,
                                                          bool transparent) {
    auto &cache = preview ? previewInstancedBuffers_ : transparent ? transparentInstancedBuffers_ : instancedBuffers_;
    auto &info = cache[model];
    // 既存のバッファがない、または必要なインスタンス数が現在の最大数を超える場合、新しいバッファを作成する
    if (!info.buffer || info.maxInstances < numInstances) {
        info.maxInstances = numInstances + 64;

        // D3D12_HEAP_PROPERTIES と D3D12_RESOURCE_DESC を使ってバッファを作成
        auto heapProps = Engine::GraphicsHelpers::HeapProperties(D3D12_HEAP_TYPE_UPLOAD);
        auto resDesc = Engine::GraphicsHelpers::BufferDescription(sizeof(InstanceData) * info.maxInstances);

        // 既存のバッファがある場合は解放する
        HRESULT hr = object3dCommon_->GetDxCommon()->GetDevice()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &resDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(&info.buffer));
        if (FAILED(hr)) {
            throw std::runtime_error(
                std::format("Stage instance buffer allocation failed: 0x{:08X}", static_cast<unsigned>(hr)));
        }
    }
    return info.buffer.Get();
}

// 既存のオブジェクトを全て削除してリストをクリアする
void StageRenderer::Clear() {
    turningObjects_.clear();
    turnEmitters_.clear();
    turnEffectPhase_ = kTurnFeedbackPhaseCount;
    turnEffectsTime_ = 0;
    turnMotion_.Reset();
    goalObjects_.clear();
    goalVisual_ = GoalVisualState::Uninitialized;
    onOffVisualObjects_.clear();
    onOffVisualInitialized_ = false;
    activeObjectCount_ = 0;  // 再利用するモデルを残し、使用中の範囲だけリセットする。
    previewObjects_.clear(); // プレビューも一緒にクリア
    crumblingFloorInstances_.clear();
    movingFloorInstances_.clear(); // 動く足場の管理リストもクリアしてダングリングポインタを防ぐ
    enemyInstances_.clear();       // 敵の管理リストもクリア
    clouds_.clear();               // 背景雲のリストもクリア
    timedBlockInstances_.clear();  // 時間差ブロックリストをクリア

    pSwitchObjects_.clear();
    pBlockObjects_.clear();

    wallObjects_.clear();

    // グループ管理データもクリア
    renderGroups_.clear();
    previewRenderGroups_.clear();
    objectToInstanceMap_.clear();

    // モデル別バッファは容量が足りる間再利用する。回転や配置のたびにGPU確保し直さない。
    previewState_.reset();

    activeObjectCount_ = 0;
}

// ON/OFF切り替えの結果を、対応ブロックの見た目へ反映する。
void StageRenderer::ApplyOnOffVisualState(const StageMap &stageMap) {
    if (legacyStageScan_) {
        for (Engine::Object3d *obj : StageOnOffVisualController::Apply(stageMap, objects_)) {
            MarkDirty(obj);
        }
        return;
    }
    const bool isOn = stageMap.IsOnState();
    if (onOffVisualInitialized_ && lastOnOffVisualState_ == isOn) {
        return;
    }
    for (const auto &[type, obj] : onOffVisualObjects_) {
        if (const auto color = SwitchColors::Get(type, isOn, false)) {
            obj->SetColor(*color);
        }
    }
    // 半透明グループへの所属も、スイッチが変わった時だけ更新する。
    if (!onOffVisualObjects_.empty()) {
        RebuildTransparencyGroups();
    }
    lastOnOffVisualState_ = isOn;
    onOffVisualInitialized_ = true;
}

// 配置プレビュー表示機能の実装
void StageRenderer::SetPlacementPreview(const StageMap &stageMap, const Int3 &cursorIndex, BlockType type, int customId,
                                        float rotationY, int validity) {
    const auto state = PlacementPreviewState::Make(stageMap, cursorIndex, type, customId, rotationY, validity,
                                                   UsesDioramaStyle(stageMap), blockScale_);
    if (!legacyPreviewAllocation_ && previewState_ && *previewState_ == state) {
        return;
    }
    previewState_ = state;
    StagePlacementPreviewBuilder::Build(
        previewObjects_, object3dCommon_,
        {UsesDioramaStyle(stageMap) ? dioramaGrass_.get() : groundModel_.get(),
         UsesDioramaStyle(stageMap) ? dioramaBridge_.get() : wallModel_.get(), ladderModel_.get(), crumbleModel_.get(),
         iceBlockModel_.get(), movingFloorModel_.get()},
        blockScale_, stageMap, cursorIndex, type, customId, rotationY, validity, !legacyPreviewAllocation_);
    BuildPreviewRenderGroups();
}

// 配置プレビューの一時オブジェクトを消し、比較用状態を無効にする。
void StageRenderer::ClearPlacementPreview() {
    previewState_.reset();

    // プレビューグループもクリア
    previewRenderGroups_.clear();
}

// 指定したモデルと位置・スケール・回転を使ってオブジェクトを生成し、リストに追加して返す
Engine::Object3d *StageRenderer::CreateStageObject(Engine::Model *model, const Engine::Vector3 &position,
                                                   const Engine::Vector3 &scale, const Engine::Vector3 &rotation,
                                                   BlockType type) {
    Engine::Object3d *obj = nullptr;
    if (activeObjectCount_ >= objects_.size()) {
        auto newObj = std::make_unique<Engine::Object3d>();
        newObj->InitializeForInstancing(object3dCommon_);
        obj = newObj.get();
        objects_.push_back(std::move(newObj));
    } else {
        obj = objects_[activeObjectCount_].get();
    }
    activeObjectCount_++;

    obj->SetModel(model);
    obj->SetPosition(position);
    obj->SetScale(scale);
    obj->SetRotation(rotation);
    // プールから再利用したオブジェクトにも、登録された全マテリアル値を適用し直す。
    const auto &material = BlockMaterials::Get(type);
    obj->SetColor({1, 1, 1, material.alpha});
    obj->SetShininess(material.shininess);
    obj->SetMetallic(material.metallic);
    obj->SetEmissive(material.emissive);

    // Matte miniature materials reuse the existing instance draw and shadow passes.
    if (model == dioramaGrass_.get() || model == dioramaStone_.get() || model == dioramaBridge_.get()) {
        obj->SetShininess(0.08f);
        obj->SetEnvironmentCoefficient(0.0f);
        const int tile =
            static_cast<int>(position.x) * 17 + static_cast<int>(position.y) * 13 + static_cast<int>(position.z) * 7;
        const float shade = 0.96f + static_cast<float>((tile % 5 + 5) % 5) * 0.01f;
        obj->SetColor({shade, shade, shade, 1.0f});
    } else {
        obj->SetEnvironmentCoefficient(0.0f);
    }

    // 初期化後に行列を更新しておく
    if (type == BlockType::OnOffSwitch || type == BlockType::OnBlock || type == BlockType::OffBlock) {
        onOffVisualObjects_.push_back({type, obj});
    }
    obj->Update(Engine::Math::MakeIdentity4x4());
    return obj;
}

// PSwitchのON/OFF状態に応じて、PSwitchとPBlockの見た目を更新する
void StageRenderer::ApplyPSwitchVisualState(const StageMap &stageMap) {
    for (Engine::Object3d *obj : StagePSwitchVisualController::Apply(stageMap, pSwitchObjects_, pBlockObjects_)) {
        MarkDirty(obj);
    }
}

// --- 高速インスタンシング用：レンダーグループの構築 ---
void StageRenderer::BuildRenderGroups() {
    renderGroups_.clear();
    objectToInstanceMap_.clear();
    std::unordered_map<Engine::Model *, size_t> modelToGroupIndex;

    // 各オブジェクトをモデルごとにグループ化
    for (size_t i = 0; i < activeObjectCount_; ++i) {
        Engine::Object3d *obj = objects_[i].get();
        if (!obj || !obj->GetModel()) {
            continue;
        }

        // モデルごとにグループ化するためのマップを使用
        Engine::Model *model = obj->GetModel();
        auto it = modelToGroupIndex.find(model);
        size_t groupIndex = 0;

        // モデルがまだグループ化されていない場合、新しいグループを作成
        if (it == modelToGroupIndex.end()) {
            groupIndex = renderGroups_.size();
            modelToGroupIndex[model] = groupIndex;
            RenderGroup group;
            group.model = model;
            renderGroups_.push_back(std::move(group));
        } else {
            // 既存のグループがある場合、そのインデックスを取得
            groupIndex = it->second;
        }

        // インスタンス情報をグループに追加
        RenderInstance inst;
        inst.object = obj;
        inst.index = i;
        renderGroups_[groupIndex].instances.push_back(inst);

        // オブジェクトの生ポインタから逆引きマップへの登録
        objectToInstanceMap_[obj] = {groupIndex, renderGroups_[groupIndex].instances.size() - 1};
    }

    // 各グループのデータをキャッシュに書き込み、初期バッファを作成
    for (auto &group : renderGroups_) {
        UINT numInstances = static_cast<UINT>(group.instances.size());
        group.instanceData.resize(numInstances);
        group.buffer = GetOrCreateInstancedBuffer(group.model, numInstances);
        group.maxInstances = numInstances;
        group.isDirty = true; // 初回は転送が必要

        // GPUバッファに初期データを転送
        InstanceData *dataBegin = nullptr;
        HRESULT hr = group.buffer->Map(0, nullptr, (void **)&dataBegin);
        if (SUCCEEDED(hr)) {
            for (UINT i = 0; i < numInstances; ++i) {
                Engine::Object3d *obj = group.instances[i].object;
                const auto &tf = obj->GetTransform();
                group.instanceData[i].world = Engine::Math::MakeAffineMatrix(tf.scale, tf.rotate, tf.translate);

                const auto &mat = obj->GetMaterial();
                group.instanceData[i].color = mat.color;
                group.instanceData[i].shininess = mat.shininess;
                group.instanceData[i].metallic = mat.metallic;
                group.instanceData[i].emissive = mat.emissive;

                dataBegin[i] = group.instanceData[i];
            }
            group.buffer->Unmap(0, nullptr);
        }
        group.isDirty = false; // 初回データ転送完了
    }
}

// --- 高速インスタンシング用：プレビュー用レンダーグループの構築 ---
void StageRenderer::BuildPreviewRenderGroups() {
    previewRenderGroups_.clear();
    std::unordered_map<Engine::Model *, size_t> modelToGroupIndex;

    // 各プレビューオブジェクトをモデルごとにグループ化
    for (size_t i = 0; i < previewObjects_.size(); ++i) {
        Engine::Object3d *obj = previewObjects_[i].get();
        if (!obj || !obj->GetModel()) {
            continue;
        }

        // モデルごとにグループ化するためのマップを使用
        Engine::Model *model = obj->GetModel();
        auto it = modelToGroupIndex.find(model);
        size_t groupIndex = 0;
        // モデルがまだグループ化されていない場合、新しいグループを作成
        if (it == modelToGroupIndex.end()) {
            groupIndex = previewRenderGroups_.size();
            modelToGroupIndex[model] = groupIndex;
            RenderGroup group;
            group.model = model;
            previewRenderGroups_.push_back(std::move(group));
        } else {
            // 既存のグループがある場合、そのインデックスを取得
            groupIndex = it->second;
        }

        // インスタンス情報をグループに追加
        RenderInstance inst;
        inst.object = obj;
        inst.index = i;
        previewRenderGroups_[groupIndex].instances.push_back(inst);
    }

    // プレビューオブジェクト用のバッファ更新
    for (auto &group : previewRenderGroups_) {
        // インスタンス数を取得
        UINT numInstances = static_cast<UINT>(group.instances.size());
        group.instanceData.resize(numInstances);
        group.buffer = GetOrCreateInstancedBuffer(group.model, numInstances, true);
        group.maxInstances = numInstances;
        group.isDirty = true; // 初回は転送が必要

        // GPUバッファに初期データを転送
        InstanceData *dataBegin = nullptr;
        HRESULT hr = group.buffer->Map(0, nullptr, (void **)&dataBegin);

        // 転送が成功した場合、各インスタンスのデータをコピー
        if (SUCCEEDED(hr)) {
            for (UINT i = 0; i < numInstances; ++i) {
                Engine::Object3d *obj = group.instances[i].object;
                const auto &tf = obj->GetTransform();
                group.instanceData[i].world = Engine::Math::MakeAffineMatrix(tf.scale, tf.rotate, tf.translate);

                // マテリアル情報もコピー
                const auto &mat = obj->GetMaterial();
                group.instanceData[i].color = mat.color;
                group.instanceData[i].shininess = mat.shininess;
                group.instanceData[i].metallic = mat.metallic;
                group.instanceData[i].emissive = mat.emissive;

                // キャッシュデータをGPUバッファにコピー
                dataBegin[i] = group.instanceData[i];
            }
            group.buffer->Unmap(0, nullptr);
        }
        group.isDirty = false; // 転送完了
    }
}

// --- 高速インスタンシング用：変更されたオブジェクトのキャッシュ更新とDirty化 ---
void StageRenderer::SetGoalVisual(GoalVisualState state) {
    constexpr float kCollectedGoalScale = .0001f;
    constexpr float kVisibleGoalScale = .8f;
    if (goalVisual_ == state) {
        return;
    }
    goalVisual_ = state;
    for (auto *obj : goalObjects_) {
        obj->SetColor(state == GoalVisualState::Locked ? Engine::Vector4{.42f, .53f, .58f, 1}
                                                       : Engine::Vector4{1, .9f, .48f, 1});
        obj->SetEmissive(state == GoalVisualState::Locked ? 0.0f : .28f);
        const float size = state == GoalVisualState::Reached ? kCollectedGoalScale : kVisibleGoalScale;
        obj->SetScale({blockScale_.x * size, blockScale_.y * size, blockScale_.z * size});
        MarkDirty(obj);
    }
}

// 地形が変わった範囲を記録し、必要な部分の再構築を要求する。
void StageRenderer::MarkDirty(Engine::Object3d *obj) {
    auto it = objectToInstanceMap_.find(obj);
    if (it != objectToInstanceMap_.end()) {
        size_t groupIdx = it->second.first;
        size_t instIdx = it->second.second;
        auto &group = renderGroups_[groupIdx];

        // 範囲チェックをしてからキャッシュデータを更新
        if (instIdx < group.instanceData.size()) {
            const auto &tf = obj->GetTransform();
            group.instanceData[instIdx].world = Engine::Math::MakeAffineMatrix(tf.scale, tf.rotate, tf.translate);

            // マテリアル情報も更新
            const auto &mat = obj->GetMaterial();
            group.instanceData[instIdx].color = mat.color;
            group.instanceData[instIdx].shininess = mat.shininess;
            group.instanceData[instIdx].metallic = mat.metallic;
            group.instanceData[instIdx].emissive = mat.emissive;

            group.isDirty = true; // 次回の描画/影描画時にGPUへ再転送する
        }
    }
}

// --- 高速インスタンシング用：透明描画グループの再構築 ---
void StageRenderer::RebuildTransparencyGroups() {
    renderGroups_.clear();
    transparentRenderGroups_.clear();
    objectToInstanceMap_.clear();

    // オブジェクトをモデルごとにグループ化するラムダ関数
    auto addToGroups = [&](std::vector<RenderGroup> &groups, Engine::Object3d *obj, size_t index) {
        Engine::Model *model = obj->GetModel();

        // 既存のグループを検索
        RenderGroup *targetGroup = nullptr;
        // 既存のグループが見つからなければ新しいグループを作成
        for (auto &group : groups) {
            if (group.model == model) {
                targetGroup = &group;
                break;
            }
        }

        // 既存のグループが見つからなければ新しいグループを作成
        if (!targetGroup) {
            RenderGroup group;
            group.model = model;
            groups.push_back(std::move(group));
            targetGroup = &groups.back();
        }

        // インスタンス情報をグループに追加
        RenderInstance inst;
        inst.object = obj;
        inst.index = index;

        // インスタンスのインデックスを取得してから追加
        size_t instanceIndex = targetGroup->instances.size();
        targetGroup->instances.push_back(inst);

        // ★通常描画グループだけ MarkDirty 用マップに登録
        if (&groups == &renderGroups_) {
            size_t groupIndex = 0;
            for (size_t i = 0; i < renderGroups_.size(); ++i) {
                if (&renderGroups_[i] == targetGroup) {
                    groupIndex = i;
                    break;
                }
            }
            objectToInstanceMap_[obj] = {groupIndex, instanceIndex};
        }
    };

    // MovingFloorオブジェクトかどうかを判定するラムダ関数
    auto isMovingFloorObject = [&](Engine::Object3d *obj) {
        for (const auto &instance : movingFloorInstances_) {
            if (instance.object == obj) {
                return true;
            }
        }
        return false;
    };

    // 全てのオブジェクトを走査して、透明か不透明かでグループ分けする
    for (size_t i = 0; i < activeObjectCount_; ++i) {
        Engine::Object3d *obj = objects_[i].get();
        if (!obj || !obj->GetModel()) {
            continue;
        }

        // ★最重要：MovingFloorは絶対に通常描画
        if (isMovingFloorObject(obj)) {
            obj->SetColor({1.0f, 1.0f, 1.0f, 1.0f});
            addToGroups(renderGroups_, obj, i);
            continue;
        }

        // マテリアルのアルファ値を取得して透明か不透明かを判定
        const auto &mat = obj->GetMaterial();

        // 透明度が0.99未満なら透明描画グループに追加、そうでなければ通常描画グループに追加
        if (mat.color.w < 0.99f) {
            addToGroups(transparentRenderGroups_, obj, i);
        } else {
            addToGroups(renderGroups_, obj, i);
        }
    }

    // 同じモデルでも不透明・半透明は別バッファにし、再構築時には確保済みの容量を使う。
    auto buildGroupData = [&](std::vector<RenderGroup> &groups, bool transparent) {
        for (auto &group : groups) {
            UINT numInstances = static_cast<UINT>(group.instances.size());
            group.instanceData.resize(numInstances);
            group.buffer = GetOrCreateInstancedBuffer(group.model, numInstances, false, transparent);
            group.maxInstances = numInstances;

            // Dirtyフラグを立てて、次回の描画時にGPUバッファに転送する
            group.isDirty = true;

            // GPUバッファに初期データを転送
            InstanceData *dataBegin = nullptr;
            HRESULT hr = group.buffer->Map(0, nullptr, (void **)&dataBegin);

            // 転送が成功した場合、各インスタンスのデータをコピー
            if (SUCCEEDED(hr)) {
                for (UINT i = 0; i < numInstances; ++i) {
                    Engine::Object3d *obj = group.instances[i].object;
                    const auto &tf = obj->GetTransform();
                    const auto &mat = obj->GetMaterial();

                    group.instanceData[i].world = Engine::Math::MakeAffineMatrix(tf.scale, tf.rotate, tf.translate);
                    group.instanceData[i].color = mat.color;
                    group.instanceData[i].shininess = mat.shininess;
                    group.instanceData[i].metallic = mat.metallic;
                    group.instanceData[i].emissive = mat.emissive;

                    dataBegin[i] = group.instanceData[i];
                }
                group.buffer->Unmap(0, nullptr);
            }

            group.isDirty = false;
        }
    };

    buildGroupData(renderGroups_, false);
    buildGroupData(transparentRenderGroups_, true);
}

// 壁の透明化処理を更新する
void StageRenderer::UpdateWallTransparency(const Engine::Vector3 &cameraPos, const Engine::Vector3 &playerPos,
                                           bool enableTransparency, float transparencyAlpha, int currentStageIndex) {
    // 壁の透明化処理を適用する
    StageWallTransparencyController::Apply(wallObjects_, cameraPos, playerPos, enableTransparency, transparencyAlpha,
                                           currentStageIndex);
    RebuildTransparencyGroups();
}

// 雲の透明化処理を更新する
void StageRenderer::UpdateCloudTransparency(const Engine::Vector3 &cameraPos, const Engine::Vector3 &playerPos) {
    // カメラから自機への視線ベクトルを計算
    Engine::Vector3 viewLine = {playerPos.x - cameraPos.x, playerPos.y - cameraPos.y, playerPos.z - cameraPos.z};

    // 視線ベクトルの長さの二乗を計算
    float lineLenSq = viewLine.x * viewLine.x + viewLine.y * viewLine.y + viewLine.z * viewLine.z;

    // 視線ベクトルがほぼゼロの場合は処理をスキップ
    if (lineLenSq <= 0.0001f) {
        return;
    }

    // 雲のリストを走査して、視線に近い雲を透明化する
    for (auto &cloud : clouds_) {
        for (size_t i = 0; i < cloud.objects.size(); ++i) {
            Engine::Object3d *obj = cloud.objects[i].get();

            // 雲オブジェクトが存在しない場合はスキップ
            if (!obj) {
                continue;
            }

            // 雲の位置を取得
            Engine::Vector3 cloudPos = obj->GetPosition();

            Engine::Vector3 cameraToCloud = {cloudPos.x - cameraPos.x, cloudPos.y - cameraPos.y,
                                             cloudPos.z - cameraPos.z};

            // カメラ→自機の線分上のどの位置に雲が近いか
            float t = (cameraToCloud.x * viewLine.x + cameraToCloud.y * viewLine.y + cameraToCloud.z * viewLine.z) /
                      lineLenSq;

            // カメラより手前、または自機より奥は対象外
            if (t < 0.0f || t > 1.0f) {
                obj->SetScale(cloud.localScales[i]);
                continue;
            }

            // 視線上の最近接点を計算
            Engine::Vector3 closestPoint = {cameraPos.x + viewLine.x * t, cameraPos.y + viewLine.y * t,
                                            cameraPos.z + viewLine.z * t};

            float dx = cloudPos.x - closestPoint.x;
            float dy = cloudPos.y - closestPoint.y;
            float dz = cloudPos.z - closestPoint.z;

            float distSqToViewLine = dx * dx + dy * dy + dz * dz;

            // 視線に近い雲だけ消す
            if (distSqToViewLine < 16.0f) {
                obj->SetScale({0.0f, 0.0f, 0.0f});
            } else {
                obj->SetScale(cloud.localScales[i]);
            }
        }
    }
}

// 回転後のモデル姿勢を保存し、対象の島だけを元の見た目へ戻して補間を始める。
void StageRenderer::BeginRegionTurn(const StageMap &map, const RotationRegion &region, bool reverse) {
    turningObjects_.clear();
    PrepareTurnEmitters(map, region);
    turnEffectsTime_ = 0;
    turnEffectPhase_ = 0;
    turnReverse_ = reverse;
    turnPivot_ = {(region.x + (region.size - 1) * .5f) * blockScale_.x, 0,
                  (region.z + (region.size - 1) * .5f) * blockScale_.z};
    for (size_t i = 0; i < activeObjectCount_; ++i) {
        auto *obj = objects_[i].get();
        const auto target = obj->GetTransform();
        const float x = target.translate.x / blockScale_.x, z = target.translate.z / blockScale_.z;
        if (x >= region.x - .5f && x < region.x + region.size - .5f && z >= region.z - .5f &&
            z < region.z + region.size - .5f) {
            turningObjects_.push_back({obj, target});
        }
    }
    turnMotion_.Begin(reverse, region.size);
    turnUpdated_ = std::chrono::steady_clock::now();
    AdvanceRegionTurn(0, lastLightVP_);
}
// インスタンス描画と影の両方へ、同じ回転途中の行列を渡す。
void StageRenderer::AdvanceRegionTurn(float deltaTime, const Engine::Matrix4x4 &lightVP) {
    turnMotion_.Advance(deltaTime);
    UpdateTurnFeedback(deltaTime);
    for (const auto &entry : turningObjects_) {
        const auto pose = turnMotion_.Sample(entry.target, turnPivot_);
        entry.object->SetPosition(pose.translate);
        entry.object->SetRotation(pose.rotate);
        entry.object->Update(lightVP);
        MarkDirty(entry.object);
    }
    if (!turnMotion_.Active()) {
        turningObjects_.clear();
    }
}

// 外縁は砂埃と落石、地形の表面は砂埃だけを発生させる。
void StageRenderer::PrepareTurnEmitters(const StageMap &map, const RotationRegion &region) {
    turnEmitters_.clear();
    const auto addSources = [&](const std::vector<Engine::Vector3> &sources, bool emitStones) {
        for (const auto &source : sources) {
            const Engine::Vector3 position{source.x * blockScale_.x, source.y * blockScale_.y,
                                           source.z * blockScale_.z};
            turnEmitters_.push_back({position, emitStones});
        }
    };
    addSources(IslandTurnDustSources::FindEdges(map, region), true);
    addSources(IslandTurnDustSources::FindSurfaces(map, region), false);
}

// 始動・回転途中・停止の4回だけ発生させ、フレーム数に粒数を依存させない。
void StageRenderer::UpdateTurnFeedback(float deltaTime) {
    struct Burst {
        float time;
        float strength;
    };
    const float duration = turnMotion_.TotalDuration();
    const std::array<Burst, kTurnFeedbackPhaseCount> bursts{
        {{0, 1.1f}, {duration * .26f, .6f}, {duration * .55f, .6f}, {duration, 1.5f}}};
    if (std::isfinite(deltaTime) && deltaTime > 0) {
        turnEffectsTime_ += deltaTime;
    }
    while (turnEffectPhase_ < bursts.size() && turnEffectsTime_ >= bursts[turnEffectPhase_].time) {
        EmitTurnFeedback(bursts[turnEffectPhase_].strength);
        ++turnEffectPhase_;
    }
}

// 回転途中の表面位置へ、外向きの動きと回転方向の勢いを重ねて通知する。
void StageRenderer::EmitTurnFeedback(float strength) {
    if (!turnFeedback_) {
        return;
    }
    constexpr float kQuarterTurn = Engine::Math::kHalfPi;
    constexpr float kOutwardSpeed = .8f;
    constexpr float kInheritedRotation = .06f;
    const float duration = turnMotion_.TotalDuration();
    const float progress = std::clamp(turnEffectsTime_ / duration, 0.f, 1.f);
    const float direction = turnReverse_ ? -1.f : 1.f;
    const float angularSpeed = direction * kQuarterTurn * 6 * progress * (1 - progress) / duration;
    for (const auto &emitter : turnEmitters_) {
        const Engine::Transform target{{1, 1, 1}, {0, 0, 0}, emitter.position};
        const auto position = turnMotion_.Sample(target, turnPivot_).translate;
        const float offsetX = position.x - turnPivot_.x;
        const float offsetZ = position.z - turnPivot_.z;
        const float radius = (std::max)(1.f, std::hypot(offsetX, offsetZ));
        const Engine::Vector3 velocity{offsetX / radius * kOutwardSpeed - offsetZ * angularSpeed * kInheritedRotation,
                                       -.2f,
                                       offsetZ / radius * kOutwardSpeed + offsetX * angularSpeed * kInheritedRotation};
        turnFeedback_(position, velocity, strength, emitter.emitStones);
    }
}

// 床・壁の素材を一箇所で解決し、従来の草地や橋の指定との互換性を保つ。
Engine::Model *StageRenderer::ResolveTerrainModel(const StageMap &map, const MapCell &cell,
                                                  const Int3 &position) const {
    const int materialIndex = TerrainMaterials::Index(cell.variant);
    if (materialIndex >= 0) {
        return terrainMaterialModels_[materialIndex].get();
    }
    if (cell.type == BlockType::Ground) {
        if (!UsesDioramaStyle(map)) {
            return groundModel_.get();
        }
        const auto *above = map.GetCell(position.x, position.y + 1, position.z);
        return above && above->isSolid ? dioramaStone_.get() : dioramaGrass_.get();
    }
    if (!UsesDioramaStyle(map)) {
        return wallModel_.get();
    }
    return cell.variant == 1 ? dioramaBridge_.get() : dioramaStone_.get();
}

// 影・通常・透過描画が共有するインスタンス転送。Map成否とDirty更新の規則を保つ。
void StageRenderer::UploadInstanceGroup(RenderGroup &group, UINT count) {
    if (group.isDirty) {
        InstanceData *dataBegin = nullptr;
        HRESULT hr = group.buffer->Map(0, nullptr, (void **)&dataBegin);
        if (SUCCEEDED(hr)) {
            std::memcpy(dataBegin, group.instanceData.data(), sizeof(InstanceData) * count);
            group.buffer->Unmap(0, nullptr);
        }
        group.isDirty = false; // 転送完了
    }
}
