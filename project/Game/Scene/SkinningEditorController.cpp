#include "SkinningEditorController.h"
#include "MathConstants.h"
#include "Player.h"
#include "Object3dCommon.h"
#include "DirectXCommon.h"
#include "TextureManager.h"
#include "ParticleManager.h"
#include "externals/imgui/imgui.h"
#include "json.hpp"

#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio> // sprintf_s
#include <cstdint>
#include <fstream>
#include <limits>
#include <sstream>

#include "EditorAssetPaths.h"

using EditorAssetPaths::GetDisplayFileName;
using EditorAssetPaths::SplitModelPath;

namespace {
using Json = nlohmann::json;
bool IsObjAssetIndex(int index, int objStartIndex, int gltfStartIndex) {
    return index >= objStartIndex && index < gltfStartIndex;
}
// ジョイント行列から拡大率とシアーを除き、向きと位置だけを取り出す。
// モデル側の拡大率が武器へ重複適用されることによる巨大化を防ぐ。
Engine::Matrix4x4 MakeRigidJointMatrix(const Engine::Matrix4x4 &source) {
    Engine::Matrix4x4 result = Engine::Math::MakeIdentity4x4();

    for (int row = 0; row < 3; ++row) {
        const float x = source.m[row][0];
        const float y = source.m[row][1];
        const float z = source.m[row][2];
        const float length = std::sqrt(x * x + y * y + z * z);

        if (length > 0.0001f) {
            result.m[row][0] = x / length;
            result.m[row][1] = y / length;
            result.m[row][2] = z / length;
        }
    }

    result.m[3][0] = source.m[3][0];
    result.m[3][1] = source.m[3][1];
    result.m[3][2] = source.m[3][2];
    return result;
}
// レベルの基準フォルダを使い、モデル参照先を解決する。
std::string ResolveLevelModelPath(const std::string &fileName) {
    if (fileName.empty()) {
        return "";
    }

    std::filesystem::path path(fileName);
    if (path.has_parent_path() && std::filesystem::exists(path)) {
        return path.generic_string();
    }
    if (path.has_parent_path()) {
        return path.generic_string();
    }

    const std::string stem = path.stem().string();
    std::vector<std::filesystem::path> candidates;
    candidates.push_back(std::filesystem::path("Resources/Models") / stem / (stem + ".obj"));
    candidates.push_back(std::filesystem::path("Resources/Models") / (stem + ".obj"));
    candidates.push_back(std::filesystem::path("Resources/Models") / stem / fileName);

    for (const auto &candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate.generic_string();
        }
    }

    return fileName;
}
Json Vector3ToJson(const Engine::Vector3 &value) {
    return Json::array({value.x, value.y, value.z});
}
// JSONの数値配列を、エディタ用の3次元ベクトルへ変換する。
Engine::Vector3 JsonToVector3(const Json &value, const Engine::Vector3 &fallback) {
    if (!value.is_array() || value.size() < 3) {
        return fallback;
    }

    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
}
// モデルと同じ場所から、対応するサムネイル画像を探す。
std::string FindSidecarThumbnailPath(const std::string &modelPath) {
    if (modelPath == "Default") {
        return "";
    }

    const std::filesystem::path path(modelPath);
    const std::filesystem::path directory = path.parent_path();
    const std::filesystem::path stem = path.stem();
    const char *extensions[] = {".png", ".jpg", ".jpeg"};

    for (const char *extension : extensions) {
        std::filesystem::path thumbnailPath = directory / (stem.string() + extension);
        if (std::filesystem::exists(thumbnailPath)) {
            std::string result = thumbnailPath.string();
            std::replace(result.begin(), result.end(), '\\', '/');
            return result;
        }
    }

    return "";
}
}

// namespace

// ==========================================================
//  SkinningEditorController::Initialize
//  SkinnedObject・デバッグキューブ・グリッド線・モデルリストを生成する
// ==========================================================
void SkinningEditorController::Initialize(Engine::Object3dCommon *object3dCommon, Engine::DirectXCommon *dxCommon,
                                          Engine::TextureManager *textureManager) {
    // 依存ポインタを保存 (所有権は持たない)
    object3dCommon_ = object3dCommon;
    dxCommon_ = dxCommon;
    textureManager_ = textureManager;
    LoadWeaponAttachmentSettings();

    // ----------------------------------------------------------
    // 1. glTF モデルのスキャン (Resources/Models 以下を再帰探索)
    // ----------------------------------------------------------
    ScanGltfModels();

    // ----------------------------------------------------------
    // 2. デバッグ用立方体モデルの読み込み (スケルトン描画に使用)
    // ----------------------------------------------------------
    debugCubeModel_ = std::unique_ptr<Engine::Model>(
        Engine::Model::CreateFromOBJ(dxCommon, "Resources/Models/cube", "cube.obj", textureManager));

    // ----------------------------------------------------------
    // 3. プレビュー用 SkinnedObject の生成と初期化
    //    起動時はインデックス 0 (デフォルト人型) で初期化する
    // ----------------------------------------------------------
    skinnedObject_ = std::make_unique<Engine::SkinnedObject>();
    int restoredModelIndex = 0;
    if (!savedPreviewModelPath_.empty()) {
        const auto savedModel = std::find(modelPaths_.begin(), modelPaths_.end(), savedPreviewModelPath_);
        if (savedModel != modelPaths_.end()) {
            restoredModelIndex = static_cast<int>(std::distance(modelPaths_.begin(), savedModel));
        }
    }
    ApplyPreviewModelChange(restoredModelIndex);
    skinnedObject_->SetPosition({0.0f, 0.0f, 0.0f}); // 地面 (Y=0) に接地
    skinnedObject_->SetScale({1.0f, 1.0f, 1.0f});

    // 武器フォルダを走査するため、自作モデルはフォルダへ追加するだけで選択候補になる。
    ScanWeaponModels();
    if (!weaponPaths_.empty()) {
        LoadSelectedWeapon();
    } else {
        weaponStatus_ = "No weapon models in Resources/Models/weapon.";
    }

    // ----------------------------------------------------------
    // 4. デバッグ用グリッド線の生成 (-10m 〜 +10m / 1m 刻み / X軸・Z軸方向)
    // ----------------------------------------------------------
    for (int i = -10; i <= 10; ++i) {
        // === X 方向に並ぶ縦線 (Z 方向に伸びる) ===
        auto lineX = Engine::Object3d::Create(object3dCommon, debugCubeModel_.get());
        lineX->SetPosition({(float)i, 0.0f, 0.0f});
        lineX->SetScale({0.015f, 0.002f, 10.0f}); // 極細・薄い
        lineX->SetRotation({0.0f, 0.0f, 0.0f});
        lineX->SetEnableLighting(false);
        // 中央 (X=0) は赤 (X軸色)、その他はグレー
        lineX->SetColor((i == 0) ? Engine::Vector4{0.8f, 0.2f, 0.2f, 1.0f}
                                 : Engine::Vector4{0.35f, 0.35f, 0.38f, 1.0f});
        gridLines_.push_back(std::move(lineX));

        // === Z 方向に並ぶ横線 (X 方向に伸びる) ===
        auto lineZ = Engine::Object3d::Create(object3dCommon, debugCubeModel_.get());
        lineZ->SetPosition({0.0f, 0.0f, (float)i});
        lineZ->SetScale({10.0f, 0.002f, 0.015f});
        lineZ->SetRotation({0.0f, 0.0f, 0.0f});
        lineZ->SetEnableLighting(false);
        // 中央 (Z=0) は青 (Z軸色)、その他はグレー
        lineZ->SetColor((i == 0) ? Engine::Vector4{0.2f, 0.2f, 0.8f, 1.0f}
                                 : Engine::Vector4{0.35f, 0.35f, 0.38f, 1.0f});
        gridLines_.push_back(std::move(lineZ));
    }
}

// ==========================================================
//  SkinningEditorController::Update
//  レイキャスト選択・SkinnedObject 更新・グリッド線更新
// ==========================================================
void SkinningEditorController::Update(Engine::DirectXCommon *dxCommon, Engine::Input *input, Engine::Camera *camera,
                                      const Engine::Matrix4x4 &lightVP, bool isGuiCaptured,
                                      Engine::ParticleManager *particleManager) {
    thumbnailLoadsRemaining_ = 2;

    // ImGui描画中の即時切替は、そのフレームの描画コマンドが参照中の
    // GPUバッファを解放してしまう。次フレーム先頭でGPU完了後に差し替える。
    if (pendingModelIndex_ >= 0) {
        const int requestedModelIndex = pendingModelIndex_;
        pendingModelIndex_ = -1;
        if (dxCommon_) {
            dxCommon_->WaitForGpu();
        }
        ApplyPreviewModelChange(requestedModelIndex);
    }

    // ----------------------------------------------------------
    // 1. レイキャストによるジョイントクリック選択
    //    OBJ モードはスケルトンがないためこのブロックをスキップする
    //    (以前は関数全体を return していたため、カメラ更新も止まっていた → 修正済み)
    // ----------------------------------------------------------
    if (!isObjPreviewMode_ && skinnedObject_) {

        // ----------------------------------------------------------
        // 1. レイキャストによるジョイントクリック選択
        //    ImGui がマウスをキャプチャしている時はスキップする
        // ----------------------------------------------------------
        const auto &mouse = input->GetMouseState();
        static bool mouse0Pre = false;
        bool mouse0Trigger = mouse.buttons[0] && !mouse0Pre; // 左クリック立ち上がり
        mouse0Pre = mouse.buttons[0];

        if (mouse0Trigger && !isGuiCaptured) {
            // デバッグビルド時は左側 320px のオフセットがあるため補正する
            float mouseX = static_cast<float>(mouse.posX);
#ifndef NDEBUG
            mouseX -= 320.0f;          // ビューポートの X オフセット (左パネル幅)
            float drawWidth = 1280.0f; // ビューポートの幅
#else
            float drawWidth = static_cast<float>(Engine::WinApp::kClientWidth);
#endif
            // NDC 座標に変換 (-1 〜 +1)
            float ndcX = (2.0f * mouseX) / drawWidth - 1.0f;
            float ndcY = 1.0f - (2.0f * static_cast<float>(mouse.posY)) / Engine::WinApp::kClientHeight;

            // ビュー・プロジェクション行列の逆行列でレイをワールド空間に変換
            Engine::Matrix4x4 vp = Engine::Math::Multiply(camera->GetViewMatrix(), camera->GetProjectionMatrix());
            Engine::Matrix4x4 invVP = Engine::Math::Inverse(vp);

            // クリップ空間の Near / Far 点を逆投影するラムダ
            auto transformVec = [](const Engine::Vector4 &v, const Engine::Matrix4x4 &m) -> Engine::Vector4 {
                return {
                    v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0] + v.w * m.m[3][0],
                    v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1] + v.w * m.m[3][1],
                    v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2] + v.w * m.m[3][2],
                    v.x * m.m[0][3] + v.y * m.m[1][3] + v.z * m.m[2][3] + v.w * m.m[3][3],
                };
            };

            Engine::Vector4 nearW4 = transformVec({ndcX, ndcY, 0.0f, 1.0f}, invVP);
            Engine::Vector4 farW4 = transformVec({ndcX, ndcY, 1.0f, 1.0f}, invVP);

            Engine::Vector3 nearWorld = {nearW4.x / nearW4.w, nearW4.y / nearW4.w, nearW4.z / nearW4.w};
            Engine::Vector3 farWorld = {farW4.x / farW4.w, farW4.y / farW4.w, farW4.z / farW4.w};

            Engine::Vector3 rayOrigin = nearWorld;
            Engine::Vector3 rayDir = Engine::Math::Normalize(Engine::Math::Subtract(farWorld, nearWorld));

            // オブジェクトのワールド行列を使ってジョイントのワールド位置を計算
            const auto &joints = skinnedObject_->GetModel()->GetJoints();
            Engine::Matrix4x4 objWorld = Engine::Math::MakeAffineMatrix(
                skinnedObject_->GetScale(), skinnedObject_->GetRotation(), skinnedObject_->GetPosition());

            // 各ジョイントとレイの球交差判定 → 最も手前のジョイントを選択
            int closestJointIndex = -1;
            float minT = FLT_MAX;
            const float clickRadius = 0.22f; // ボーンが選択しやすいよう少し大きめに設定

            for (size_t i = 0; i < joints.size(); ++i) {
                Engine::Matrix4x4 jointWorld = Engine::Math::Multiply(joints[i].globalMatrix, objWorld);
                Engine::Vector3 jointPos = {jointWorld.m[3][0], jointWorld.m[3][1], jointWorld.m[3][2]};

                // レイと球の交差判定 (代数的手法)
                Engine::Vector3 m = Engine::Math::Subtract(rayOrigin, jointPos);
                float b = m.x * rayDir.x + m.y * rayDir.y + m.z * rayDir.z;
                float c = (m.x * m.x + m.y * m.y + m.z * m.z) - (clickRadius * clickRadius);

                if (c > 0.0f && b > 0.0f) {
                    continue;
                } // 球の外側かつレイが逆方向 → スキップ

                float discr = b * b - c;
                if (discr < 0.0f) {
                    continue;
                } // 判別式が負 → 交点なし

                float t = -b - std::sqrt(discr);
                if (t < 0.0f) {
                    t = 0.0f;
                }

                if (t < minT) {
                    minT = t;
                    closestJointIndex = static_cast<int>(i);
                }
            }

            // 最も手前のジョイントを選択状態にする
            if (closestJointIndex != -1) {
                skinnedObject_->SetSelectedJointIndex(closestJointIndex);
            }
        }
    } // if (!isObjPreviewMode_ && skinnedObject_)

    // ----------------------------------------------------------
    // 2. モデルの更新 (OBJ / SkinnedObject を切り替える)
    //    OBJ モードでもここは必ず通る (レイキャストのみスキップした)
    // ----------------------------------------------------------
    if (isObjPreviewMode_ && objPreviewObject_) {
        // OBJ モード: 通常の Object3d を更新する
        objPreviewObject_->SetCamera(camera->GetViewMatrix(), camera->GetProjectionMatrix());
        objPreviewObject_->Update(lightVP);
    } else if (skinnedObject_) {
        // glTF / デフォルト人型モード: SkinnedObject を更新する
        skinnedObject_->SetCamera(camera->GetViewMatrix(), camera->GetProjectionMatrix());
        skinnedObject_->SetUseModelTexture(usePreviewModelTexture_);
        skinnedObject_->Update(dxCommon, lightVP);
    }

    UpdateHandParticleEmitter(particleManager, skinnedObject_.get());
    UpdateEquippedWeapon(skinnedObject_.get(), dxCommon, camera, lightVP);

    // Assets から配置した SceneObject は、UI で編集された Transform を毎フレーム Object3d に反映する。
    // 保存対象は SceneObject::transform 側なので、Object3d の値を直接編集せずここで同期する。
    // 選択中の配置物は Inspector でどれを編集しているか分かるように黄色寄りの色で強調する。
    for (int i = 0; i < static_cast<int>(sceneObjects_.size()); ++i) {
        SceneObject &sceneObject = sceneObjects_[i];
        if (sceneObject.disabled || !sceneObject.object) {
            continue;
        }

        sceneObject.object->SetCamera(camera->GetViewMatrix(), camera->GetProjectionMatrix());
        sceneObject.object->SetPosition(sceneObject.transform.translate);
        sceneObject.object->SetRotation(sceneObject.transform.rotate);
        sceneObject.object->SetScale(sceneObject.transform.scale);
        sceneObject.object->SetColor(i == selectedSceneObjectIndex_ ? Engine::Vector4{1.0f, 0.82f, 0.28f, 1.0f}
                                                                    : Engine::Vector4{1.0f, 1.0f, 1.0f, 1.0f});
        sceneObject.object->Update(lightVP);
    }

    // ----------------------------------------------------------
    // 3. グリッド線の更新 (カメラ行列のセットと定数バッファ転送)
    //    SkinningEditor モード中のみ呼ばれるため、ここで安全に更新する
    // ----------------------------------------------------------
    for (auto &line : gridLines_) {
        line->SetCamera(camera->GetViewMatrix(), camera->GetProjectionMatrix());
        line->Update(lightVP);
    }
}

// 手の関節のワールド位置を求め、装着エフェクトの発生位置へ反映する。
void SkinningEditorController::UpdateHandParticleEmitter(Engine::ParticleManager *particleManager,
                                                         Engine::SkinnedObject *target) {
    handParticleAttachedThisFrame_ = false;
    if (!emitHandParticles_ || !particleManager || !target) {
        if (particleManager) {
            particleManager->SetDrawGPUParticleSphere(false);
        }
        return;
    }

    // 初回だけ手に相当するジョイントを名前候補から探してキャッシュする。
    if (handParticleJointIndex_ < 0) {
        handParticleJointIndex_ = target->FindJointIndexByNameHints(
            {"left_hand", "lefthand", "hand_l", "l_hand", "hand.l", "mixamorig:lefthand", "mixamorig_left_hand"});
    }

    // アニメーション後のジョイント行列から、手の現在ワールド座標を取得する。
    Engine::Vector3 handPosition{};
    if (!target->TryGetJointWorldPosition(handParticleJointIndex_, handPosition)) {
        particleManager->SetDrawGPUParticleSphere(false);
        return;
    }

    // 毎フレーム出すと強すぎるため、一定間隔で小さな火花として発生させる。
    particleManager->SetGPUParticleEmitterPosition(handPosition);
    particleManager->ConfigureGPUParticleEmitter(0.08f, 8u, 0.11f, 0.18f);
    particleManager->SetDrawGPUParticleSphere(true);
    handParticleAttachedThisFrame_ = true;

    // 既存のヒットエフェクトを手元用に小さく調整して使う。
}

bool SkinningEditorController::PlaceSelectedAssetInScene() {
    return PlaceAssetInScene(selectedModelIndex_);
}

// 選択資産からオブジェクトを作り、編集シーンへ追加する。
bool SkinningEditorController::PlaceAssetInScene(int assetIndex) {
    // SceneObject は Model / Object3d / TextureManager を使って生成するため、
    // 初期化前に呼ばれた場合は何も作らずステータスだけ返す。
    if (!object3dCommon_ || !dxCommon_ || !textureManager_) {
        sceneEditorStatus_ = "Scene placement failed: engine systems are not ready.";
        return false;
    }
    // 今回の保存可能シーン配置は、まず静的OBJに限定する。
    // glTF は SkinnedObject とアニメーション更新が絡むため、別の SceneObject 種別として拡張する想定。
    if (!IsObjAssetIndex(assetIndex, objStartIndex_, gltfStartIndex_)) {
        sceneEditorStatus_ = "Scene placement supports static OBJ assets first.";
        return false;
    }

    // Model::CreateFromOBJ は directory と filename を別々に受け取るため、
    // Assets が保持している相対パスをここで分解する。
    std::string directory;
    std::string fileName;
    if (!SplitModelPath(modelPaths_[assetIndex], directory, fileName)) {
        sceneEditorStatus_ = "Scene placement failed: invalid model path.";
        return false;
    }

    SceneObject sceneObject;
    sceneObject.name = GetDisplayFileName(modelPaths_[assetIndex], modelNames_[assetIndex]);
    sceneObject.assetPath = modelPaths_[assetIndex];
    // 連続配置したときに完全に重ならないよう、簡単なグリッド状の初期位置にずらして置く。
    // 位置は Inspector の Transform で後から調整できる。
    sceneObject.transform.translate = {static_cast<float>(sceneObjects_.size() % 5) * 1.5f - 3.0f, 0.0f,
                                       static_cast<float>(sceneObjects_.size() / 5) * 1.5f};
    // Object3d は Model の所有権を持たないため、SceneObject 内で Model を保持して寿命を合わせる。
    sceneObject.model = Engine::Model::CreateFromOBJ(dxCommon_, directory, fileName, textureManager_);
    if (!sceneObject.model) {
        sceneEditorStatus_ = "Scene placement failed: model load failed.";
        return false;
    }

    sceneObject.object = std::make_unique<Engine::Object3d>();
    sceneObject.object->Initialize(object3dCommon_);
    sceneObject.object->SetModel(sceneObject.model.get());
    sceneObject.object->SetPosition(sceneObject.transform.translate);
    sceneObject.object->SetRotation(sceneObject.transform.rotate);
    sceneObject.object->SetScale(sceneObject.transform.scale);

    sceneObjects_.push_back(std::move(sceneObject));
    selectedSceneObjectIndex_ = static_cast<int>(sceneObjects_.size()) - 1;
    sceneEditorStatus_ = "Placed scene object: " + sceneObjects_.back().name;
    return true;
}

// 編集中の配置オブジェクトを解放し、選択状態を初期化する。
void SkinningEditorController::ClearSceneObjects() {
    sceneObjects_.clear();
    selectedSceneObjectIndex_ = -1;
    sceneEditorStatus_ = "Scene objects cleared.";
}

// 外部レベルの再生要求を取り出し、同じ要求の再実行を防ぐ。
bool SkinningEditorController::ConsumePlayRequest() {
    const bool requested = playRequest_;
    playRequest_ = false;
    return requested;
}

// 配置オブジェクトの当たり判定を、ワールド座標の箱へ展開する。
std::vector<WorldCollisionBox> SkinningEditorController::BuildWorldCollisionBoxes() const {
    std::vector<WorldCollisionBox> boxes;
    for (const SceneObject &sceneObject : sceneObjects_) {
        if (sceneObject.disabled || !sceneObject.collider.enabled ||
            (!sceneObject.collider.type.empty() && sceneObject.collider.type != "BOX")) {
            continue;
        }

        // 回転したBOXもゲームの衝突処理で扱えるよう、8頂点を内包するAABBへ変換する。
        const Engine::Matrix4x4 world = Engine::Math::MakeAffineMatrix(
            sceneObject.transform.scale, sceneObject.transform.rotate, sceneObject.transform.translate);
        const Engine::Vector3 half = {std::abs(sceneObject.collider.size.x) * 0.5f,
                                      std::abs(sceneObject.collider.size.y) * 0.5f,
                                      std::abs(sceneObject.collider.size.z) * 0.5f};
        const float highest = (std::numeric_limits<float>::max)();
        WorldCollisionBox box;
        box.minimum = {highest, highest, highest};
        box.maximum = {-highest, -highest, -highest};

        for (int x = -1; x <= 1; x += 2) {
            for (int y = -1; y <= 1; y += 2) {
                for (int z = -1; z <= 1; z += 2) {
                    const Engine::Vector3 local = {sceneObject.collider.center.x + half.x * static_cast<float>(x),
                                                   sceneObject.collider.center.y + half.y * static_cast<float>(y),
                                                   sceneObject.collider.center.z + half.z * static_cast<float>(z)};
                    const Engine::Vector3 point = {
                        local.x * world.m[0][0] + local.y * world.m[1][0] + local.z * world.m[2][0] + world.m[3][0],
                        local.x * world.m[0][1] + local.y * world.m[1][1] + local.z * world.m[2][1] + world.m[3][1],
                        local.x * world.m[0][2] + local.y * world.m[1][2] + local.z * world.m[2][2] + world.m[3][2]};
                    box.minimum.x = (std::min)(box.minimum.x, point.x);
                    box.minimum.y = (std::min)(box.minimum.y, point.y);
                    box.minimum.z = (std::min)(box.minimum.z, point.z);
                    box.maximum.x = (std::max)(box.maximum.x, point.x);
                    box.maximum.y = (std::max)(box.maximum.y, point.y);
                    box.maximum.z = (std::max)(box.maximum.z, point.z);
                }
            }
        }
        boxes.push_back(box);
    }

    return boxes;
}

// 配置モデルの参照先・変換・衝突設定を保存する。
bool SkinningEditorController::SaveSceneObjects(const std::string &filePath) {
    try {
        // 保存先フォルダがまだ無い場合でも、ボタン一発で保存できるように作成しておく。
        std::filesystem::path path(filePath);
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }

        // JSON には「復元に必要な軽い情報」だけを書く。
        // GPUリソースや Object3d は実行時リソースなので保存せず、Load 時に assetPath から再生成する。
        Json root;
        root["name"] = path.stem().string();
        root["version"] = 2;
        root["objects"] = Json::array();
        for (const SceneObject &sceneObject : sceneObjects_) {
            Json item;
            item["type"] = "MESH";
            item["name"] = sceneObject.name;
            item["file_name"] = sceneObject.assetPath;
            if (sceneObject.disabled) {
                item["disabled"] = true;
            }
            // LevelDataLoaderと保存形式を共有するため、Y-up/ラジアンから
            // Blender互換のZ-up/度へ逆変換して書き出す。
            constexpr float kRadiansToDegrees = 180.0f / Engine::Math::kPi;
            const Engine::Vector3 &position = sceneObject.transform.translate;
            const Engine::Vector3 &rotation = sceneObject.transform.rotate;
            const Engine::Vector3 &scale = sceneObject.transform.scale;
            item["transform"]["translation"] = Vector3ToJson({position.x, position.z, position.y});
            item["transform"]["rotation"] = Vector3ToJson(
                {-rotation.x * kRadiansToDegrees, rotation.z * kRadiansToDegrees, -rotation.y * kRadiansToDegrees});
            item["transform"]["scaling"] = Vector3ToJson({scale.x, scale.z, scale.y});
            if (sceneObject.collider.enabled) {
                item["collider"]["type"] = sceneObject.collider.type;
                item["collider"]["center"] = Vector3ToJson(
                    {sceneObject.collider.center.x, sceneObject.collider.center.z, sceneObject.collider.center.y});
                item["collider"]["size"] = Vector3ToJson(
                    {sceneObject.collider.size.x, sceneObject.collider.size.z, sceneObject.collider.size.y});
            }
            if (sceneObject.spawnPoint.enabled) {
                item["spawn_point"]["enabled"] = true;
                item["spawn_point"]["type"] = sceneObject.spawnPoint.type;
            }
            root["objects"].push_back(item);
        }

        std::ofstream file(filePath);
        if (!file.is_open()) {
            sceneEditorStatus_ = "Scene save failed: cannot open file.";
            return false;
        }
        file << root.dump(4);
        sceneEditorStatus_ = "Scene saved: " + filePath;
        return true;
    } catch (const std::exception &e) {
        sceneEditorStatus_ = std::string("Scene save failed: ") + e.what();
        return false;
    }
}

// 保存された配置情報を読み、編集シーンのモデルを復元する。
bool SkinningEditorController::LoadSceneObjects(const std::string &filePath) {
    try {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            sceneEditorStatus_ = "Scene load failed: cannot open file.";
            return false;
        }

        Json root;
        file >> root;
        // 課題用のversion 2、またはBlender出力JSONは共通ローダーで復元する。
        if (root.contains("name") && root.contains("objects") && root.at("objects").is_array() &&
            !root.at("objects").empty() && root.at("objects").front().contains("type")) {
            file.close();
            return LoadLevelDataIntoScene(filePath);
        }
        const Json &objects = root.value("objects", Json::array());
        // ロードは現在の配置を置き換える動作にする。
        // 既存オブジェクトと混ぜると、保存内容と画面状態が一致しづらいため。
        sceneObjects_.clear();
        selectedSceneObjectIndex_ = -1;

        for (const Json &item : objects) {
            const std::string assetPath = item.value("assetPath", "");
            std::string directory;
            std::string fileName;

            // 保存済み Transform を読み戻し、assetPath から Model/Object3d を再生成する。
            // 参照先アセットが消えていた場合は、その1件だけスキップして残りのロードを続ける。
            SceneObject sceneObject;
            sceneObject.name = item.value("name", assetPath.empty() ? std::string("Scene Object")
                                                                    : GetDisplayFileName(assetPath, assetPath));
            sceneObject.assetPath = assetPath;
            sceneObject.disabled = item.value("disabled", false);
            sceneObject.transform.translate = JsonToVector3(item.value("position", Json::array()), {0.0f, 0.0f, 0.0f});
            sceneObject.transform.rotate = JsonToVector3(item.value("rotation", Json::array()), {0.0f, 0.0f, 0.0f});
            sceneObject.transform.scale = JsonToVector3(item.value("scale", Json::array()), {1.0f, 1.0f, 1.0f});
            if (item.contains("collider") && item.at("collider").is_object()) {
                const Json &collider = item.at("collider");
                sceneObject.collider.enabled = true;
                sceneObject.collider.type = collider.value("type", "BOX");
                sceneObject.collider.center =
                    JsonToVector3(collider.value("center", Json::array()), {0.0f, 0.0f, 0.0f});
                sceneObject.collider.size = JsonToVector3(collider.value("size", Json::array()), {2.0f, 2.0f, 2.0f});
            }
            if (item.contains("spawn_point") && item.at("spawn_point").is_object()) {
                const Json &spawnPoint = item.at("spawn_point");
                sceneObject.spawnPoint.enabled = spawnPoint.value("enabled", true);
                sceneObject.spawnPoint.type = spawnPoint.value("type", "Player");
            }

            if (!assetPath.empty()) {
                if (!SplitModelPath(assetPath, directory, fileName)) {
                    continue;
                }
                sceneObject.model = Engine::Model::CreateFromOBJ(dxCommon_, directory, fileName, textureManager_);
                if (!sceneObject.model) {
                    continue;
                }

                sceneObject.object = std::make_unique<Engine::Object3d>();
                sceneObject.object->Initialize(object3dCommon_);
                sceneObject.object->SetModel(sceneObject.model.get());
            }

            sceneObjects_.push_back(std::move(sceneObject));
        }

        if (!sceneObjects_.empty()) {
            selectedSceneObjectIndex_ = 0;
        }
        sceneEditorStatus_ = "Scene loaded: " + filePath;
        return true;
    } catch (const std::exception &e) {
        sceneEditorStatus_ = std::string("Scene load failed: ") + e.what();
        return false;
    }
}

// 読み込んだレベルデータを、編集可能なシーンオブジェクトへ展開する。
bool SkinningEditorController::LoadLevelDataIntoScene(const std::string &filePath) {
    loadedLevelName_.clear();
    levelLoadTotalNodes_ = 0;
    levelLoadMeshNodes_ = 0;
    levelLoadPlacedObjects_ = 0;
    levelLoadFailedObjects_ = 0;
    levelLoadSkippedObjects_ = 0;
    levelLoadMessages_.clear();

    if (!object3dCommon_ || !dxCommon_ || !textureManager_) {
        sceneEditorStatus_ = "Level load failed: editor resources are not initialized.";
        levelLoadMessages_.push_back(sceneEditorStatus_);
        return false;
    }

    LevelData levelData;
    std::string status;
    if (!LevelDataLoader::Load(filePath, levelData, &status)) {
        sceneEditorStatus_ = status;
        levelLoadMessages_.push_back(status);
        return false;
    }
    loadedLevelName_ = levelData.name;

    // External level loading replaces the current editor placement.
    // This keeps the viewport equal to the imported JSON instead of mixing old and new objects.
    sceneObjects_.clear();
    selectedSceneObjectIndex_ = -1;

    for (const LevelObjectData &objectData : levelData.objects) {
        AppendLevelObjectRecursive(objectData);
    }

    if (!sceneObjects_.empty()) {
        selectedSceneObjectIndex_ = 0;
    }

    sceneEditorStatus_ = "Level loaded: " + levelData.name + " placed " + std::to_string(levelLoadPlacedObjects_) +
                         " / " + std::to_string(levelLoadMeshNodes_) + " mesh objects.";
    levelLoadMessages_.insert(levelLoadMessages_.begin(), sceneEditorStatus_);
    return levelLoadPlacedObjects_ > 0;
}

// 親の変換を引き継ぎ、レベルの子オブジェクトを編集シーンへ追加する。
bool SkinningEditorController::AppendLevelObjectRecursive(const LevelObjectData &objectData) {
    bool placedAny = false;
    ++levelLoadTotalNodes_;

    if (objectData.type == "MESH") {
        ++levelLoadMeshNodes_;
        if (objectData.disabled) {
            ++levelLoadSkippedObjects_;
            levelLoadMessages_.push_back("Skipped disabled: " + objectData.name);
        } else {
            const std::string resolvedModelPath = ResolveLevelModelPath(objectData.fileName);
            std::string directory;
            std::string fileName;
            if (!SplitModelPath(resolvedModelPath, directory, fileName)) {
                ++levelLoadFailedObjects_;
                levelLoadMessages_.push_back("Failed: invalid model path [" + objectData.name + "]");
            } else if (!std::filesystem::exists(resolvedModelPath)) {
                ++levelLoadFailedObjects_;
                levelLoadMessages_.push_back("Failed: missing file " + resolvedModelPath);
            } else {
                SceneObject sceneObject;
                sceneObject.name =
                    objectData.name.empty() ? GetDisplayFileName(resolvedModelPath, fileName) : objectData.name;
                sceneObject.assetPath = resolvedModelPath;
                sceneObject.transform = objectData.transform;
                sceneObject.disabled = objectData.disabled;
                sceneObject.collider = objectData.collider;
                sceneObject.spawnPoint = objectData.spawnPoint;
                sceneObject.model = Engine::Model::CreateFromOBJ(dxCommon_, directory, fileName, textureManager_);

                if (sceneObject.model) {
                    sceneObject.object = std::make_unique<Engine::Object3d>();
                    sceneObject.object->Initialize(object3dCommon_);
                    sceneObject.object->SetModel(sceneObject.model.get());
                    sceneObjects_.push_back(std::move(sceneObject));
                    ++levelLoadPlacedObjects_;
                    placedAny = true;
                    levelLoadMessages_.push_back("Placed: " + resolvedModelPath);
                } else {
                    ++levelLoadFailedObjects_;
                    levelLoadMessages_.push_back("Failed: model load failed " + resolvedModelPath);
                }
            }
        }
    } else if (objectData.spawnPoint.enabled) {
        SceneObject sceneObject;
        sceneObject.name = objectData.name.empty() ? objectData.spawnPoint.type + " SpawnPoint" : objectData.name;
        sceneObject.assetPath = "";
        sceneObject.transform = objectData.transform;
        sceneObject.disabled = objectData.disabled;
        sceneObject.spawnPoint = objectData.spawnPoint;
        sceneObjects_.push_back(std::move(sceneObject));
        ++levelLoadPlacedObjects_;
        placedAny = true;
        levelLoadMessages_.push_back("Placed spawn point: " + sceneObject.name);
    } else {
        ++levelLoadSkippedObjects_;
        levelLoadMessages_.push_back("Skipped: " + objectData.type + " [" + objectData.name + "]");
    }

    // LevelDataLoader already bakes parent transforms into each child.
    // The editor keeps a flat SceneObject list because Object3d does not own a hierarchy yet.
    for (const LevelObjectData &child : objectData.children) {
        placedAny = AppendLevelObjectRecursive(child) || placedAny;
    }

    return placedAny;
}

// ==========================================================
//  SkinningEditorController::Draw
//  グリッド線・スキニングメッシュ・スケルトンを描画する
// ==========================================================
void SkinningEditorController::UpdateEquippedWeapon(Engine::SkinnedObject *target, Engine::DirectXCommon *dxCommon,
                                                    Engine::Camera *camera, const Engine::Matrix4x4 &lightVP) {
    weaponAttachedThisFrame_ = false;
    if (!showEquippedWeapon_ || !target) {
        return;
    }
    if (!equippedWeapon_) {
        if (weaponPaths_.empty()) {
            ScanWeaponModels();
        }
        if (!LoadSelectedWeapon()) {
            return;
        }
    }

    const auto &characterJoints = target->GetModel()->GetJoints();
    if (weaponHandJointIndex_ < 0 || weaponHandJointIndex_ >= static_cast<int>(characterJoints.size())) {
        weaponHandJointIndex_ = target->FindJointIndexByNameHints(
            {"right_hand", "righthand", "hand_r", "r_hand", "hand.r", "mixamorig:righthand", "mixamorig_right_hand"});
    }

    Engine::Matrix4x4 handWorld{};
    if (!target->TryGetJointWorldMatrix(weaponHandJointIndex_, handWorld)) {
        weaponStatus_ = "Right-hand joint was not found.";
        return;
    }

    equippedWeapon_->SetCamera(camera->GetViewMatrix(), camera->GetProjectionMatrix());
    equippedWeapon_->Update(dxCommon, lightVP);

    // glTFの原点が柄に置かれているとは限らない。
    // 先に握り位置を原点へ移し、その原点を右手ジョイントへ一致させる。
    const Engine::Matrix4x4 gripToOrigin =
        Engine::Math::MakeTranslateMatrix({-weaponGripPoint_.x, -weaponGripPoint_.y, -weaponGripPoint_.z});
    const Engine::Matrix4x4 localAttachment = Engine::Math::MakeAffineMatrix(
        weaponAttachmentTransform_.scale, weaponAttachmentTransform_.rotate, weaponAttachmentTransform_.translate);
    const Engine::Matrix4x4 rigidHandWorld = MakeRigidJointMatrix(handWorld);
    const Engine::Matrix4x4 weaponWorld =
        Engine::Math::Multiply(Engine::Math::Multiply(gripToOrigin, localAttachment), rigidHandWorld);
    equippedWeapon_->GetObject3d()->UpdateWithWorldMatrix(weaponWorld, lightVP);
    weaponStatus_ = "Attached to: " + characterJoints[static_cast<size_t>(weaponHandJointIndex_)].name;
    weaponAttachedThisFrame_ = true;
}

// 関節に付けた装備の位置と向きを、現在の姿勢へ追従させる。
void SkinningEditorController::UpdateDebugViewAttachments(Engine::SkinnedObject *target,
                                                          Engine::DirectXCommon *dxCommon, Engine::Camera *camera,
                                                          const Engine::Matrix4x4 &lightVP,
                                                          Engine::ParticleManager *particleManager) {
    if (!target) {
        if (particleManager) {
            particleManager->SetDrawGPUParticleSphere(false);
        }
        return;
    }

    // プレビューとは別スケルトンを扱うため、毎フレーム名前から安全に再解決する。
    handParticleJointIndex_ = -1;
    weaponHandJointIndex_ = -1;
    UpdateHandParticleEmitter(particleManager, target);
    UpdateEquippedWeapon(target, dxCommon, camera, lightVP);
}

// デバッグ表示中の、関節に装着したモデルを描画する。
void SkinningEditorController::DrawDebugViewAttachments() {
    if (showEquippedWeapon_ && equippedWeapon_) {
        equippedWeapon_->Draw();
    }
}

// 装着先の関節と装備の補正変換を、GUIで編集する。
void SkinningEditorController::DrawDebugViewAttachmentImGui(Engine::SkinnedObject *target) {
    ImGui::SeparatorText("CG4 Debug Equipment");
    if (ImGui::Checkbox("Equip Large Sword (Right Hand)", &showEquippedWeapon_)) {
        weaponHandJointIndex_ = -1;
        if (showEquippedWeapon_ && !equippedWeapon_) {
            if (weaponPaths_.empty()) {
                ScanWeaponModels();
            }
            LoadSelectedWeapon();
        }
    }
    if (ImGui::Checkbox("GPU Particles (Left Hand)", &emitHandParticles_)) {
        handParticleJointIndex_ = -1;
    }

    if (target) {
        ImGui::Checkbox("Use Character Texture", &usePreviewModelTexture_);
        target->SetUseModelTexture(usePreviewModelTexture_);
    }

    ImGui::Text("Weapon models found: %zu", weaponPaths_.size());
    ImGui::TextColored(weaponAttachedThisFrame_ ? ImVec4(0.35f, 1.0f, 0.45f, 1.0f) : ImVec4(1.0f, 0.55f, 0.30f, 1.0f),
                       "Weapon: %s", showEquippedWeapon_ ? weaponStatus_.c_str() : "OFF");
    ImGui::TextColored(
        handParticleAttachedThisFrame_ ? ImVec4(0.35f, 1.0f, 0.45f, 1.0f) : ImVec4(1.0f, 0.55f, 0.30f, 1.0f),
        "Left-hand GPU particles: %s",
        emitHandParticles_ ? (handParticleAttachedThisFrame_ ? "Attached" : "Joint not resolved") : "OFF");
    ImGui::TextDisabled("Sword follows RightHand / particles follow LeftHand.");
}

// 装備として選べるモデルファイルを探し、資産一覧を更新する。
void SkinningEditorController::ScanWeaponModels() {
    weaponPaths_.clear();
    weaponNames_.clear();

    const std::filesystem::path weaponDirectory = "Resources/Models/weapon";
    if (!std::filesystem::exists(weaponDirectory)) {
        selectedWeaponIndex_ = 0;
        return;
    }

    for (const auto &entry : std::filesystem::recursive_directory_iterator(weaponDirectory)) {
        if (!entry.is_regular_file()) {
            continue;
        }

        std::string extension = entry.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
        if (extension != ".gltf" && extension != ".glb") {
            continue;
        }

        weaponPaths_.push_back(entry.path().generic_string());
        weaponNames_.push_back(entry.path().stem().string());
    }

    std::vector<size_t> order(weaponPaths_.size());
    for (size_t index = 0; index < order.size(); ++index) {
        order[index] = index;
    }
    std::sort(order.begin(), order.end(),
              [this](size_t left, size_t right) { return weaponNames_[left] < weaponNames_[right]; });

    std::vector<std::string> sortedPaths;
    std::vector<std::string> sortedNames;
    sortedPaths.reserve(order.size());
    sortedNames.reserve(order.size());
    for (size_t index : order) {
        sortedPaths.push_back(weaponPaths_[index]);
        sortedNames.push_back(weaponNames_[index]);
    }
    weaponPaths_ = std::move(sortedPaths);
    weaponNames_ = std::move(sortedNames);
    selectedWeaponIndex_ =
        std::clamp(selectedWeaponIndex_, 0, (std::max)(0, static_cast<int>(weaponPaths_.size()) - 1));
}

// 選択中の装備モデルを読み込み、アタッチ設定を適用する。
bool SkinningEditorController::LoadSelectedWeapon() {
    if (!object3dCommon_ || !dxCommon_ || !textureManager_ || selectedWeaponIndex_ < 0 ||
        selectedWeaponIndex_ >= static_cast<int>(weaponPaths_.size())) {
        weaponStatus_ = "Weapon selection is invalid.";
        return false;
    }

    auto weapon = std::make_unique<Engine::SkinnedObject>();
    weapon->InitializeFromGltf(object3dCommon_, dxCommon_, weaponPaths_[selectedWeaponIndex_], textureManager_);
    weapon->SetUseModelTexture(true);
    weapon->SetShowSkeleton(false);
    equippedWeapon_ = std::move(weapon);
    weaponHandJointIndex_ = -1;
    weaponStatus_ = "Loaded: " + weaponPaths_[selectedWeaponIndex_];
    return true;
}

// 装備の取付先と補正変換を、保存ファイルから復元する。
void SkinningEditorController::LoadWeaponAttachmentSettings() {
    const std::filesystem::path settingsPath = "Resources/Settings/skinning_editor_weapon.json";
    std::ifstream input(settingsPath);
    if (!input.is_open()) {
        return;
    }

    try {
        const Json settings = Json::parse(input);
        const auto readVector3 = [&settings](const char *key, Engine::Vector3 &value) {
            if (!settings.contains(key) || !settings[key].is_array() || settings[key].size() != 3) {
                return;
            }
            value.x = settings[key][0].get<float>();
            value.y = settings[key][1].get<float>();
            value.z = settings[key][2].get<float>();
        };

        readVector3("position", weaponAttachmentTransform_.translate);
        readVector3("rotation", weaponAttachmentTransform_.rotate);
        readVector3("scale", weaponAttachmentTransform_.scale);
        readVector3("grip_point", weaponGripPoint_);
        savedPreviewModelPath_ = settings.value("character_model", std::string{});
    } catch (const std::exception &) {
        weaponStatus_ = "Weapon pose settings could not be read.";
    }
}

// 装備の取付先と補正変換を保存する。
void SkinningEditorController::SaveWeaponAttachmentSettings() const {
    const std::filesystem::path settingsPath = "Resources/Settings/skinning_editor_weapon.json";
    std::error_code directoryError;
    std::filesystem::create_directories(settingsPath.parent_path(), directoryError);

    Json settings;
    settings["position"] = {weaponAttachmentTransform_.translate.x, weaponAttachmentTransform_.translate.y,
                            weaponAttachmentTransform_.translate.z};
    settings["rotation"] = {weaponAttachmentTransform_.rotate.x, weaponAttachmentTransform_.rotate.y,
                            weaponAttachmentTransform_.rotate.z};
    settings["scale"] = {weaponAttachmentTransform_.scale.x, weaponAttachmentTransform_.scale.y,
                         weaponAttachmentTransform_.scale.z};
    settings["grip_point"] = {weaponGripPoint_.x, weaponGripPoint_.y, weaponGripPoint_.z};
    if (selectedModelIndex_ >= 0 && selectedModelIndex_ < static_cast<int>(modelPaths_.size())) {
        settings["character_model"] = modelPaths_[selectedModelIndex_];
    }

    std::ofstream output(settingsPath);
    if (output.is_open()) {
        output << settings.dump(2);
    }
}

// モデル・関節・配置のエディタの表示対象を選び、描画コマンドを記録する。
void SkinningEditorController::Draw(Engine::Object3dCommon *object3dCommon, Engine::Camera *camera) {
    // グリッド線の描画 (モードに関わらず常に表示)
    for (auto &line : gridLines_) {
        line->Draw();
    }

    for (auto &sceneObject : sceneObjects_) {
        if (!sceneObject.disabled && sceneObject.object) {
            sceneObject.object->Draw();
        }
    }

    if (isObjPreviewMode_ && objPreviewObject_) {
        // OBJ モード: 通常の Object3d として描画 (スケルトンなし)
        objPreviewObject_->Draw();

    } else if (skinnedObject_) {
        // glTF / デフォルト人型モード: スキニングメッシュとスケルトンを描画
        skinnedObject_->Draw();
        skinnedObject_->DrawSkeleton(object3dCommon, debugCubeModel_.get(), camera->GetViewMatrix(),
                                     camera->GetProjectionMatrix());
        if (showEquippedWeapon_ && equippedWeapon_) {
            equippedWeapon_->Draw();
        }
    }
}

// ==========================================================
//  SkinningEditorController::DrawShadow
//  シャドウマップへの描画 (スキニングメッシュが影を落とすため)
// ==========================================================
void SkinningEditorController::DrawShadow(const Engine::Matrix4x4 &lightVP) {
    for (auto &sceneObject : sceneObjects_) {
        if (!sceneObject.disabled && sceneObject.object) {
            sceneObject.object->DrawShadow(lightVP);
        }
    }

    if (isObjPreviewMode_ && objPreviewObject_) {
        // OBJ モード: 通常の Object3d で影描画
        objPreviewObject_->DrawShadow(lightVP);
    } else if (skinnedObject_) {
        // glTF / デフォルト人型モード
        skinnedObject_->DrawShadow(lightVP);
    }
}

// 外部レベルを再読み込みし、編集シーンの配置へ反映する。
bool SkinningEditorController::ReloadExternalLevel(const std::string &filePath) {
    if (filePath.empty()) {
        return false;
    }
    strncpy_s(levelDataPath_, filePath.c_str(), _TRUNCATE);
    strncpy_s(sceneFilePath_, filePath.c_str(), _TRUNCATE);
    return LoadLevelDataIntoScene(filePath);
}

// ==========================================================
//  SkinningEditorController::ScanGltfModels  [private]
//  Resources/Models 以下の .gltf/.glb ファイルをスキャンしてリストに追加する
// ==========================================================
void SkinningEditorController::ScanGltfModels() {
    modelPaths_.clear();
    modelNames_.clear();
    assetThumbnailHandles_.clear();
    assetHasThumbnail_.clear();

    assetThumbnailPaths_.clear();
    assetThumbnailAttempted_.clear();
    // 一覧の走査ではパスだけを調べ、GPU画像は必要になったときに読む。
    auto appendModelAsset = [this](const std::string &displayName, const std::string &modelPath) {
        modelNames_.push_back(displayName);
        modelPaths_.push_back(modelPath);
        assetThumbnailPaths_.push_back(FindSidecarThumbnailPath(modelPath));
        assetThumbnailAttempted_.push_back(false);
        assetThumbnailHandles_.push_back({});
        assetHasThumbnail_.push_back(false);
    };

    // ----------------------------------------------------------
    // インデックス 0 : デフォルト人型 (組み込みスキニング)
    // ----------------------------------------------------------
    appendModelAsset("Default Humanoid (Skinning)", "Default");

    // ----------------------------------------------------------
    // インデックス 1以降 : Resources/Models 以下の OBJ を再帰スキャン
    //   OBJ は静止モデルとして Object3d で表示する
    // ----------------------------------------------------------
    objStartIndex_ = static_cast<int>(modelPaths_.size()); // OBJ の開始位置を記録
    const std::string modelsDir = "Resources/Models";
    if (std::filesystem::exists(modelsDir)) {
        for (const auto &entry : std::filesystem::recursive_directory_iterator(modelsDir)) {
            if (!entry.is_regular_file()) {
                continue;
            }
            std::string ext = entry.path().extension().string();
            if (ext != ".obj") {
                continue;
            }

            std::string relPath = entry.path().string();
            std::replace(relPath.begin(), relPath.end(), '\\', '/');
            appendModelAsset("[OBJ] " + entry.path().filename().string(), relPath);
            // ファイル名だけ表示 (例: player.obj)
        }
    }

    // ----------------------------------------------------------
    // OBJ の後 : glTF / GLB を再帰スキャン
    //   glTF は SkinnedObject でアニメーション付き表示する
    // ----------------------------------------------------------
    gltfStartIndex_ = static_cast<int>(modelPaths_.size()); // glTF の開始位置を記録
    if (std::filesystem::exists(modelsDir)) {
        for (const auto &entry : std::filesystem::recursive_directory_iterator(modelsDir)) {
            if (!entry.is_regular_file()) {
                continue;
            }
            std::string ext = entry.path().extension().string();
            if (ext != ".gltf" && ext != ".glb") {
                continue;
            }

            std::string relPath = entry.path().string();
            std::replace(relPath.begin(), relPath.end(), '\\', '/');
            appendModelAsset("[glTF] " + entry.path().filename().string(), relPath);
        }
    }
}

// ==========================================================
//  SkinningEditorController::ChangePreviewModel  [private]
//  プレビュー SkinnedObject を指定インデックスのモデルで再初期化する
// ==========================================================
void SkinningEditorController::ChangePreviewModel(int index) {
    if (index < 0 || index >= static_cast<int>(modelPaths_.size())) {
        return;
    }

    // 実際のGPUリソース差し替えは、次回Updateの先頭まで遅延させる。
    pendingModelIndex_ = index;
}

// プレビュー対象のモデルを差し替え、依存する選択・姿勢情報を整える。
void SkinningEditorController::ApplyPreviewModelChange(int index) {
    // モデルごとにジョイント配列が異なるため、装備先を再検索する。
    weaponHandJointIndex_ = -1;

    if (index < 0 || index >= static_cast<int>(modelPaths_.size())) {
        return;
    }
    selectedModelIndex_ = index;
    savedPreviewModelPath_ = modelPaths_[index];

    // モデルごとにジョイント名が違うため、プレビュー切り替え時に検索をやり直す。
    handParticleJointIndex_ = -1;
    handParticleTimer_ = 0.0f;

    if (index == 0) {
        // ----------------------------------------------------------
        // デフォルト人型 (組み込みスキニング) : SkinnedObject で表示
        // ----------------------------------------------------------
        isObjPreviewMode_ = false;
        skinnedObject_->Initialize(object3dCommon_, dxCommon_, textureManager_);

    } else if (index >= objStartIndex_ && index < gltfStartIndex_) {
        // ----------------------------------------------------------
        // OBJ モデル : Object3d + Model で表示 (スキニングなし)
        //   directoryPath と filename に分割して CreateFromOBJ に渡す
        // ----------------------------------------------------------
        isObjPreviewMode_ = true;

        // フルパスからディレクトリとファイル名を分離する
        std::string fullPath = modelPaths_[index];
        size_t lastSlash = fullPath.rfind('/');
        std::string dir = (lastSlash != std::string::npos) ? fullPath.substr(0, lastSlash) : ".";
        std::string file = (lastSlash != std::string::npos) ? fullPath.substr(lastSlash + 1) : fullPath;

        // OBJ を Model としてロードして Object3d にセット
        objPreviewModel_ =
            std::unique_ptr<Engine::Model>(Engine::Model::CreateFromOBJ(dxCommon_, dir, file, textureManager_));

        objPreviewObject_ = Engine::Object3d::Create(object3dCommon_, objPreviewModel_.get());
        objPreviewObject_->SetPosition({0.0f, 0.0f, 0.0f});
        objPreviewObject_->SetScale({1.0f, 1.0f, 1.0f});
        objPreviewObject_->SetRotation({0.0f, 0.0f, 0.0f});

    } else if (index >= gltfStartIndex_) {
        // ----------------------------------------------------------
        // glTF モデル : SkinnedObject でアニメーション付き表示
        // ----------------------------------------------------------
        isObjPreviewMode_ = false;
        skinnedObject_->InitializeFromGltf(object3dCommon_, dxCommon_, modelPaths_[index], textureManager_);
    }

    SaveWeaponAttachmentSettings();
}

// ==========================================================
//  SkinningEditorController::ApplyModelToPlayer  [private]
//  現在選択中のモデルをゲームプレイ用プレイヤーに反映する
// ==========================================================
void SkinningEditorController::ApplyModelToPlayer(Player *player, Engine::Model *defaultObjModel) {
    activeGameModelIndex_ = selectedModelIndex_;
    if (!player) {
        return;
    }

    if (activeGameModelIndex_ == 0) {
        // ----------------------------------------------------------
        // デフォルト人型スキニング
        // ----------------------------------------------------------
        appliedObjModel_.reset();
        player->InitializeWithDefaultSkinned(object3dCommon_, dxCommon_, textureManager_);

    } else if (activeGameModelIndex_ >= objStartIndex_ && activeGameModelIndex_ < gltfStartIndex_) {
        // ----------------------------------------------------------
        // OBJ モデルをプレイヤーに適用
        //   Player::Initialize() は Model* を受け取るため、
        //   プレビュー用の objPreviewModel_ をそのまま渡す
        //   (Player は Model の所有権を持たないので安全)
        // ----------------------------------------------------------
        std::string fullPath = modelPaths_[activeGameModelIndex_];
        size_t lastSlash = fullPath.rfind('/');
        std::string dir = (lastSlash != std::string::npos) ? fullPath.substr(0, lastSlash) : ".";
        std::string file = (lastSlash != std::string::npos) ? fullPath.substr(lastSlash + 1) : fullPath;

        appliedObjModel_ =
            std::unique_ptr<Engine::Model>(Engine::Model::CreateFromOBJ(dxCommon_, dir, file, textureManager_));

        if (appliedObjModel_) {
            player->Initialize(object3dCommon_, appliedObjModel_.get());
        } else {
            // フォールバック: デフォルト OBJ モデルを使用
            player->Initialize(object3dCommon_, defaultObjModel);
        }

    } else if (activeGameModelIndex_ >= gltfStartIndex_) {
        // ----------------------------------------------------------
        // glTF モデルをプレイヤーに適用
        // ----------------------------------------------------------
        appliedObjModel_.reset();
        player->InitializeWithSkinnedGltf(object3dCommon_, dxCommon_, modelPaths_[activeGameModelIndex_],
                                          textureManager_);
    }

    if (hasCustomMotionFile_ && player->IsSkinned() && player->GetSkinnedObject()) {
        if (player->GetSkinnedObject()->LoadMotion(motionPath_)) {
            player->GetSkinnedObject()->SetPlayAnimation(false);
            player->GetSkinnedObject()->SetPlayCustomAnimation(true);
            motionStatus_ = std::string("Applied model and motion to player: ") + motionPath_;
        } else {
            motionStatus_ = std::string("Applied model, but motion load failed: ") + motionPath_;
        }
    }

    // プレイヤーをデフォルトのスタート位置に配置
    player->SetPosition({0.0f, 1.5f, 0.0f});
}

// 一度に全素材を転送しない。画面に必要な分を1フレーム2枚まで読み、再走査時も再利用する。
void SkinningEditorController::EnsureAssetThumbnail(int index) {
    if (index < 0 || index >= static_cast<int>(assetThumbnailPaths_.size()) || assetThumbnailAttempted_[index] ||
        assetThumbnailPaths_[index].empty() || !textureManager_ || !dxCommon_ || thumbnailLoadsRemaining_ <= 0) {
        return;
    }
    --thumbnailLoadsRemaining_;
    assetThumbnailAttempted_[index] = true;
    const uint32_t texture = textureManager_->LoadTexture(assetThumbnailPaths_[index]);
    if (texture == 0) {
        return;
    }
    auto cached = assetThumbnailCache_.find(texture);
    D3D12_GPU_DESCRIPTOR_HANDLE handle{};
    if (cached != assetThumbnailCache_.end()) {
        handle = cached->second;
    } else {
        handle = dxCommon_->RegisterImGuiTexture(textureManager_->GetResource(texture),
                                                 textureManager_->GetResourceDesc(texture));
        if (handle.ptr != 0) {
            assetThumbnailCache_.emplace(texture, handle);
        }
    }
    assetThumbnailHandles_[index] = handle;
    assetHasThumbnail_[index] = handle.ptr != 0;
}
