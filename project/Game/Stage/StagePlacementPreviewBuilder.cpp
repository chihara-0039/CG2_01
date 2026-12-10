#include "StagePlacementPreviewBuilder.h"

#include <cmath>
#include <array>
#include "../Block/PlacementPlan.h"
#include "Model.h"
#include "Object3d.h"
#include "Object3dCommon.h"

namespace {
// プレビュー用のスタイル情報をまとめる構造体
struct PreviewStyle {
    Engine::Vector4 color{1.0f, 1.0f, 1.0f, 0.4f};
    Engine::Model *model = nullptr;
    bool canPreview = true;
};

// カーソル位置のブロック種別とカスタムパーツIDに応じて、プレビュー用の色とモデルを決定する。
PreviewStyle ResolvePreviewStyle(const StageMap &stageMap, const StagePlacementPreviewBuilder::Models &models,
                                 BlockType type, int customId) {

    PreviewStyle style;
    style.model = models.wall;

    // カスタムパーツは登録済みスロットの色とベースモデルを優先して使う。
    if (customId >= 1 && customId <= 5) {
        const auto *part = stageMap.GetCustomPart(customId);
        if (part) {
            style.color = {part->colorR, part->colorG, part->colorB, 0.4f};
            style.model = (part->baseType == BlockType::Ladder) ? models.ladder : models.wall;
        }
        return style;
    }

    // 同じ選択手順へ、種類ごとの色とModels内の参照先だけを渡す。
    using Models = StagePlacementPreviewBuilder::Models;
    struct Definition {
        BlockType type;
        Engine::Vector4 color;
        decltype(&Models::wall) model;
    };
    static constexpr std::array<Definition, 7> kDefinitions{{
        {BlockType::Wall, {1, .4f, .4f, .4f}, &Models::wall},
        {BlockType::TransparentBlock, {1, 1, 1, .4f}, &Models::wall},
        {BlockType::Ladder, {.4f, 1, .4f, .4f}, &Models::ladder},
        {BlockType::Ground, {.7f, .7f, .7f, .4f}, &Models::ground},
        {BlockType::IceBlock, {.5f, .85f, 1, .4f}, &Models::iceBlock},
        {BlockType::MovingFloor, {.9f, .65f, .4f, .4f}, &Models::movingFloor},
        {BlockType::CrumblingFloor, {.8f, .6f, .4f, .4f}, &Models::crumble},
    }};
    style.canPreview = false;
    for (const auto &definition : kDefinitions) {
        if (definition.type == type) {
            style.color = definition.color;
            style.model = models.*definition.model;
            style.canPreview = true;
            break;
        }
    }

    return style;
}

// プレビュー用の一時オブジェクトを作成するヘルパー関数
std::unique_ptr<Engine::Object3d> CreatePreviewObject(Engine::Object3dCommon *object3dCommon, Engine::Model *model,
                                                      const Engine::Vector3 &position, const Engine::Vector3 &rotation,
                                                      const Engine::Vector3 &scale, const Engine::Vector4 &color) {

    // プレビュー専用の一時オブジェクトを作成し、呼び出し側の previewObjects に所有権を渡す。
    auto previewObject = std::make_unique<Engine::Object3d>();
    previewObject->InitializeForInstancing(object3dCommon);
    previewObject->SetModel(model);
    previewObject->SetPosition(position);
    previewObject->SetRotation(rotation);
    previewObject->SetScale(scale);
    previewObject->SetColor(color);
    return previewObject;
}
}

// カーソル位置周辺の配置可否とブロック種別に基づき、previewObjectsを作り直す。
void StagePlacementPreviewBuilder::Build(std::vector<std::unique_ptr<Engine::Object3d>> &previewObjects,
                                         Engine::Object3dCommon *object3dCommon, const Models &models,
                                         const Engine::Vector3 &blockScale, const StageMap &stageMap,
                                         const Int3 &cursorIndex, BlockType type, int customId, float rotationY,
                                         int validity, bool reuseObjects) {

    // プレビューはカーソル移動や選択変更のたびに作り直すため、前回分を先に消す。
    if (!reuseObjects) {
        previewObjects.clear();
    }
    size_t activeCount = 0;

    PreviewStyle style = ResolvePreviewStyle(stageMap, models, type, customId);
    if (!style.canPreview || !style.model) {
        // 未対応ブロックやモデル未設定の場合は、古いプレビューを消した状態で終了する。
        previewObjects.clear();
        return;
    }

    const auto plan = Placement::Make(stageMap, cursorIndex, type, customId, rotationY);
    if (validity == 1) {
        style.color = {.15f, 1.0f, .55f, .60f};
    }
    if (validity == 2) {
        style.color = {1.0f, .12f, .18f, .68f};
    }
    for (const auto &cell : plan.cells) {
        Engine::Model *model = style.model;
        if (customId >= 1 && customId <= 5) {
            model = cell.type == BlockType::Ladder ? models.ladder : models.wall;
        }
        if (!model) {
            continue;
        }
        if (activeCount >= previewObjects.size()) {
            previewObjects.push_back(
                CreatePreviewObject(object3dCommon, model, {0, 0, 0}, {0, 0, 0}, blockScale, style.color));
        }
        auto &object = previewObjects[activeCount++];
        object->SetModel(model);
        object->SetPosition(
            {static_cast<float>(cell.index.x), static_cast<float>(cell.index.y), static_cast<float>(cell.index.z)});
        object->SetRotation({1.57f, cell.rotationY, 0});
        object->SetScale(blockScale);
        object->SetColor(style.color);
        object->SetEmissive(validity != 0 ? 1.15f : 0.0f);
    }
    previewObjects.resize(activeCount);
}
