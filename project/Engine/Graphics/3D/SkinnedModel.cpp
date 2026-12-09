#define NOMINMAX
#include "SkinnedModel.h"
#include <array>
#include <string_view>
#include <limits>
#include <optional>
#include "GltfLoader.h"
#include "MyMath.h"
#include <cassert>
#include <cmath>
#include <algorithm>

namespace {
// 行列にNaNや無限大が含まれていないか検証する。
bool IsFiniteMatrix(const Matrix4x4 &matrix) {
    for (const auto &row : matrix.m) {
        for (float value : row) {
            if (!std::isfinite(value)) {
                return false;
            }
        }
    }
    return true;
}

// 不正なスキニング重みを補正し、負値や非有限値を除く。
float SanitizeWeight(float weight) {
    if (!std::isfinite(weight) || weight <= 0.0f) {
        return 0.0f;
    }
    return weight;
}

// 座標を行列で変換し、w 成分で透視除算する。
Vector3 TransformCoord(const Vector3 &position, const Matrix4x4 &matrix) {
    float homogeneousW =
        position.x * matrix.m[0][3] + position.y * matrix.m[1][3] + position.z * matrix.m[2][3] + matrix.m[3][3];
    if (std::abs(homogeneousW) < 1e-5f) {
        homogeneousW = 1.0f;
    }
    return {(position.x * matrix.m[0][0] + position.y * matrix.m[1][0] + position.z * matrix.m[2][0] + matrix.m[3][0]) /
                homogeneousW,
            (position.x * matrix.m[0][1] + position.y * matrix.m[1][1] + position.z * matrix.m[2][1] + matrix.m[3][1]) /
                homogeneousW,
            (position.x * matrix.m[0][2] + position.y * matrix.m[1][2] + position.z * matrix.m[2][2] + matrix.m[3][2]) /
                homogeneousW};
}

// 法線を行列の回転・スケール成分で変換し、単位ベクトルに戻す。
Vector3 TransformNormal(const Vector3 &normal, const Matrix4x4 &matrix) {
    Vector3 transformedNormal = {normal.x * matrix.m[0][0] + normal.y * matrix.m[1][0] + normal.z * matrix.m[2][0],
                                 normal.x * matrix.m[0][1] + normal.y * matrix.m[1][1] + normal.z * matrix.m[2][1],
                                 normal.x * matrix.m[0][2] + normal.y * matrix.m[1][2] + normal.z * matrix.m[2][2]};
    return Math::Normalize(transformedNormal);
}

}

// 保持するGPU資源と参照を解放する。
SkinnedModel::~SkinnedModel() {
    if (cpuSkinnedVertexBuffer_ && mappedSkinnedVertices_) {
        cpuSkinnedVertexBuffer_->Unmap(0, nullptr);
        mappedSkinnedVertices_ = nullptr;
    }

    if (jointBuffer_ && mappedPalette_) {
        jointBuffer_->Unmap(0, nullptr);
        mappedPalette_ = nullptr;
    }

    if (skinningInformationBuffer_ && mappedSkinningInformation_) {
        skinningInformationBuffer_->Unmap(0, nullptr);
        mappedSkinningInformation_ = nullptr;
    }
}

// 関節と重みを持つモデルを準備し、初期値と必要なリソースを設定する。
void SkinnedModel::Initialize(DirectXCommon *dxCommon, TextureManager *textureManager) {
    restPoseCaptured_ = false;
    // 1.
    CreateHumanoidSkeleton();

    // 2.  ()
    GenerateHumanoidMesh();

    // 3.
    SmoothWeights();

    BuildJointMetadata();

    // 4.
    if (textureManager) {
        textureHandle_ = textureManager->LoadTexture("Resources/Models/axis/uvChecker.png");
    }

    // 5.
    CreateBuffers(dxCommon);

    // 6.  Model ()
    model_ = std::make_unique<Model>();
    // model_

    // 7.  ()
    ResetPose();
    CaptureRestPose();
}

// glTFの関節・頂点・モーションを読み、変形と描画の準備をする。
void SkinnedModel::InitializeFromGltf(DirectXCommon *dxCommon, const std::string &filePath,
                                      TextureManager *textureManager, bool explorerOutfit) {
    restPoseCaptured_ = false;
    std::string texturePath;

    // glTF
    bool success =
        GltfLoader::LoadGltfModel(dxCommon, textureManager, filePath, skinnedVertices_, joints_, motions_, texturePath);

    if (!success) {
        OutputDebugStringA("Failed to load glTF model. Falling back to default humanoid mesh.\n");
        Initialize(dxCommon, textureManager);
        return;
    }

    if (explorerOutfit) {
        AddExplorerOutfit();
    }
    activeMotionIndex_ = motions_.empty() ? -1 : 0;

    if (textureManager && !texturePath.empty()) {
        textureHandle_ = textureManager->LoadTexture(texturePath);
    }

    CreateBuffers(dxCommon);

    model_ = std::make_unique<Model>();

    BuildJointMetadata();
    CaptureRestPose();
}

// 関節番号を検証し、その関節のローカル姿勢を書き換える。
bool SkinnedModel::SetJointLocalTransform(size_t jointIndex, const Vector3 &translation, const Vector3 &rotation,
                                          const Vector3 &scale) {
    if (jointIndex >= joints_.size()) {
        return false;
    }

    Joint &joint = joints_[jointIndex];
    joint.translation = translation;
    joint.rotation = rotation;
    joint.scale = scale;
    joint.isQuaternion = false;
    return true;
}

// 関節の姿勢を、保存してある基準姿勢へ戻す。
void SkinnedModel::ResetPose() {
    if (restPoseCaptured_) {
        for (auto &joint : joints_) {
            joint.translation = joint.restTranslation;
            joint.rotation = joint.restRotation;
            joint.scale = joint.restScale;
            joint.rotationQuat = joint.restRotationQuat;
            joint.isQuaternion = joint.restIsQuaternion;
        }
        return;
    }

    for (size_t i = 0; i < joints_.size(); ++i) {
        joints_[i].scale = {1.0f, 1.0f, 1.0f};

        static constexpr std::array<std::pair<std::string_view, Vector3>, 2> shoulders{{
            {"LeftShoulder", {0,0,1.3f}}, {"RightShoulder", {0,0,-1.3f}}
        }};
        joints_[i].rotation = {0,0,0};
        for (const auto &[name, rotation] : shoulders) {
            if (joints_[i].name == name) {
                joints_[i].rotation = rotation;
                break;
            }
        }
        joints_[i].rotationQuat = Math::MakeQuaternionFromEuler(joints_[i].rotation);
        joints_[i].isQuaternion = false;
    }
}

// 手続き生成モデルで使う、人型の関節階層を作る。
void SkinnedModel::CreateHumanoidSkeleton() {
    joints_.clear();

    // ()
    struct JointDef {
        std::string name;
        Vector3 globalPos;
        int parentIndex;
    };

    //  (5
    std::vector<JointDef> defs = {
        {"Pelvis", {0.0f, 0.8f, 0.0f}, -1}, // 0
        {"Spine", {0.0f, 1.1f, 0.0f}, 0},   // 1
        {"Head", {0.0f, 1.4f, 0.0f}, 1},    // 2

        {"LeftShoulder", {-0.25f, 1.3f, 0.0f}, 1}, // 3
        {"LeftElbow", {-0.5f, 1.3f, 0.0f}, 3},     // 4
        {"LeftHand", {-0.7f, 1.3f, 0.0f}, 4},      // 5

        {"RightShoulder", {0.25f, 1.3f, 0.0f}, 1}, // 6
        {"RightElbow", {0.5f, 1.3f, 0.0f}, 6},     // 7
        {"RightHand", {0.7f, 1.3f, 0.0f}, 7},      // 8

        {"LeftHip", {-0.15f, 0.7f, 0.0f}, 0},   // 9
        {"LeftKnee", {-0.15f, 0.35f, 0.0f}, 9}, // 10
        {"LeftFoot", {-0.15f, 0.0f, 0.0f}, 10}, // 11

        {"RightHip", {0.15f, 0.7f, 0.0f}, 0},    // 12
        {"RightKnee", {0.15f, 0.35f, 0.0f}, 12}, // 13
        {"RightFoot", {0.15f, 0.0f, 0.0f}, 13}   // 14
    };

    joints_.resize(defs.size());

    for (size_t i = 0; i < defs.size(); ++i) {
        joints_[i].name = defs[i].name;
        joints_[i].scale = {1.0f, 1.0f, 1.0f};
        joints_[i].rotation = {0.0f, 0.0f, 0.0f};
        joints_[i].parentIndex = defs[i].parentIndex;
        joints_[i].externalParentMatrix = Math::MakeIdentity4x4();

        // ( translation)
        if (defs[i].parentIndex == -1) {
            joints_[i].translation = defs[i].globalPos;
        } else {
            int parentIdx = defs[i].parentIndex;
            joints_[i].translation = {defs[i].globalPos.x - defs[parentIdx].globalPos.x,
                                      defs[i].globalPos.y - defs[parentIdx].globalPos.y,
                                      defs[i].globalPos.z - defs[parentIdx].globalPos.z};
        }
    }

    for (size_t i = 0; i < joints_.size(); ++i) {
        Matrix4x4 localTrans = Math::MakeTranslateMatrix(joints_[i].translation);
        //  localMatrix
        joints_[i].localMatrix = localTrans;

        if (joints_[i].parentIndex == -1) {
            joints_[i].globalMatrix = joints_[i].localMatrix;
        } else {
            int parentIdx = joints_[i].parentIndex;
            joints_[i].globalMatrix = Math::Multiply(joints_[i].localMatrix, joints_[parentIdx].globalMatrix);
        }

        //  (Inverse Bind Pose Matrix)
        joints_[i].offsetMatrix = Math::Inverse(joints_[i].globalMatrix);
    }

    BuildJointMetadata();
}

// 関節階層の参照情報を整理し、名前と親子関係を扱えるようにする。
void SkinnedModel::BuildJointMetadata() {
    rootJointIndex_ = -1;
    jointIndexMap_.clear();

    for (auto &joint : joints_) {
        joint.childIndices.clear();
    }

    for (size_t i = 0; i < joints_.size(); ++i) {
        Joint &joint = joints_[i];
        jointIndexMap_[joint.name] = static_cast<int>(i);

        if (joint.parentIndex >= 0 && joint.parentIndex < static_cast<int>(joints_.size())) {
            joints_[joint.parentIndex].childIndices.push_back(static_cast<int>(i));
        } else if (rootJointIndex_ == -1) {
            rootJointIndex_ = static_cast<int>(i);
        }
    }
}

// 現在の関節変換を、復元用の基準姿勢として保存する。
void SkinnedModel::CaptureRestPose() {
    for (auto &joint : joints_) {
        joint.restTranslation = joint.translation;
        joint.restRotation = joint.rotation;
        joint.restScale = joint.scale;
        joint.restRotationQuat = joint.rotationQuat;
        joint.restIsQuaternion = joint.isQuaternion;
    }
    restPoseCaptured_ = true;
}

// 人型の各部位を生成し、関節に追従する頂点と重みを割り当てる。
void SkinnedModel::GenerateHumanoidMesh() {
    skinnedVertices_.clear();

    //  Cube
    // Pelvis ()
    AddCubeMesh({0.0f, 0.8f, 0.0f}, {0.4f, 0.2f, 0.2f}, 0);
    // Spine ()
    AddCubeMesh({0.0f, 1.1f, 0.0f}, {0.5f, 0.4f, 0.22f}, 1);
    // Head ()
    AddCubeMesh({0.0f, 1.45f, 0.0f}, {0.2f, 0.2f, 0.2f}, 2);

    AddCubeMesh({-0.375f, 1.3f, 0.0f}, {0.25f, 0.1f, 0.1f}, 3);
    AddCubeMesh({-0.6f, 1.3f, 0.0f}, {0.2f, 0.08f, 0.08f}, 4);
    AddCubeMesh({-0.725f, 1.3f, 0.0f}, {0.07f, 0.07f, 0.07f}, 5);

    AddCubeMesh({0.375f, 1.3f, 0.0f}, {0.25f, 0.1f, 0.1f}, 6);
    AddCubeMesh({0.6f, 1.3f, 0.0f}, {0.2f, 0.08f, 0.08f}, 7);
    AddCubeMesh({0.725f, 1.3f, 0.0f}, {0.07f, 0.07f, 0.07f}, 8);

    AddCubeMesh({-0.15f, 0.525f, 0.0f}, {0.12f, 0.35f, 0.12f}, 9);
    AddCubeMesh({-0.15f, 0.175f, 0.0f}, {0.1f, 0.35f, 0.1f}, 10);
    AddCubeMesh({-0.15f, -0.05f, 0.05f}, {0.1f, 0.1f, 0.15f}, 11);

    AddCubeMesh({0.15f, 0.525f, 0.0f}, {0.12f, 0.35f, 0.12f}, 12);
    AddCubeMesh({0.15f, 0.175f, 0.0f}, {0.1f, 0.35f, 0.1f}, 13);
    AddCubeMesh({0.15f, -0.05f, 0.05f}, {0.1f, 0.1f, 0.15f}, 14);
}

// 指定した大きさと関節情報から、ボックス形状の頂点を追加する。
void SkinnedModel::AddCubeMesh(const Vector3 &center, const Vector3 &size, int jointIndex) {
    float hx = size.x * 0.5f;
    float hy = size.y * 0.5f;
    float hz = size.z * 0.5f;

    Vector3 localVertices[8] = {
        {center.x - hx, center.y - hy, center.z - hz}, // 0
        {center.x + hx, center.y - hy, center.z - hz}, // 1
        {center.x - hx, center.y + hy, center.z - hz}, // 2
        {center.x + hx, center.y + hy, center.z - hz}, // 3
        {center.x - hx, center.y - hy, center.z + hz}, // 4
        {center.x + hx, center.y - hy, center.z + hz}, // 5
        {center.x - hx, center.y + hy, center.z + hz}, // 6
        {center.x + hx, center.y + hy, center.z + hz}  // 7
    };

    struct Face {
        int idx[4];
        Vector3 normal;
    };
    Face faces[6] = {{{0, 2, 3, 1}, {0.0f, 0.0f, -1.0f}}, {{1, 3, 7, 5}, {1.0f, 0.0f, 0.0f}},
                     {{5, 7, 6, 4}, {0.0f, 0.0f, 1.0f}},  {{4, 6, 2, 0}, {-1.0f, 0.0f, 0.0f}},
                     {{2, 6, 7, 3}, {0.0f, 1.0f, 0.0f}},  {{4, 0, 1, 5}, {0.0f, -1.0f, 0.0f}}};

    for (int f = 0; f < 6; ++f) {
        int indices[6] = {faces[f].idx[0], faces[f].idx[1], faces[f].idx[2],
                          faces[f].idx[0], faces[f].idx[2], faces[f].idx[3]};

        Vector2 uvs[6] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};

        for (int i = 0; i < 6; ++i) {
            SkinnedVertexData v;
            v.position = {localVertices[indices[i]].x, localVertices[indices[i]].y, localVertices[indices[i]].z, 1.0f};
            v.normal = faces[f].normal;
            v.texcoord = uvs[i];

            v.jointIndices[0] = jointIndex;
            v.jointIndices[1] = 0;
            v.jointIndices[2] = 0;
            v.jointIndices[3] = 0;
            v.weights[0] = 1.0f;
            v.weights[1] = 0.0f;
            v.weights[2] = 0.0f;
            v.weights[3] = 0.0f;

            skinnedVertices_.push_back(v);
        }
    }
}

// 元の人体・骨格・モーションを保ち、装備を同じスキニング頂点列へ追加する。
// 帽子はHead、荷物はSpine2に固定するため、歩行中も身体に追従する。
void SkinnedModel::AddExplorerOutfit() {
    auto joint = [&](const std::string &suffix) {
        for (size_t i = 0; i < joints_.size(); ++i) {
            if (joints_[i].name.ends_with(suffix)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    };
    const int head = joint(":Head"), spine = joint(":Spine2");
    // 対応していない別のモデルへ誤った座標で装備を追加しない。
    if (head < 0 || spine < 0 || skinnedVertices_.empty()) {
        return;
    }
    const Vector4 khaki{.61f, .47f, .25f, 1}, leather{.22f, .12f, .065f, 1};
    const Vector4 olive{.24f, .31f, .16f, 1}, skin{.81f, .58f, .39f, 1};

    const std::array<std::pair<float, Vector4>, 3> clothing{{
        {.22f, leather}, {.60f, olive}, {std::numeric_limits<float>::infinity(), khaki}
    }};
    for (auto &v : skinnedVertices_) {
        const auto &name = joints_[v.jointIndices[0]].name;
        // 首の付け根を保って頭を少し小さくし、顔の横に腕を出せる余白を作る。
        if (name.find(":Head") != std::string::npos) {
            v.position.x *= .80f;
            v.position.y = .89f + (v.position.y - .89f) * .85f;
            v.position.z *= .82f;
            v.normal = Math::Normalize({v.normal.x / .80f, v.normal.y / .85f, v.normal.z / .82f});
        }

        v.color = khaki;
        for (const auto &[height, color] : clothing) {
            if (v.position.y < height) {
                v.color = color;
                break;
            }
        }
        static constexpr std::array<std::string_view, 3> skinJoints{{"Head", "Neck", "Hand"}};
        for (const auto part : skinJoints) {
            if (name.find(part) != std::string::npos) {
                v.color = skin;
                break;
            }
        }
    }
    auto box = [&](Vector3 c, Vector3 size, int bone, Vector4 color) {
        const size_t start = skinnedVertices_.size();
        AddCubeMesh(c, size, bone);
        for (size_t i = start; i < skinnedVertices_.size(); ++i) {
            skinnedVertices_[i].color = color;
        }
    };
    auto cylinder = [&](Vector3 c, float radius, float height, float flatten, int bone, Vector4 color) {
        constexpr int segments = 20;
        auto triangle = [&](Vector3 a, Vector3 b, Vector3 d, Vector3 normal) {
            for (auto p : {a, b, d}) {
                SkinnedVertexData v{};
                v.position = {p.x, p.y, p.z, 1};
                v.normal = normal;
                v.texcoord = {.5f, .5f};
                v.color = color;
                v.jointIndices[0] = bone;
                v.weights[0] = 1;
                skinnedVertices_.push_back(v);
            }
        };
        for (int i = 0; i < segments; ++i) {
            const float a = i * 6.2831853f / segments, b = (i + 1) * 6.2831853f / segments;
            Vector3 p{c.x + radius * std::cos(a), c.y - height * .5f, c.z + radius * flatten * std::sin(a)};
            Vector3 q{c.x + radius * std::cos(b), p.y, c.z + radius * flatten * std::sin(b)};
            Vector3 r{p.x, c.y + height * .5f, p.z}, s{q.x, r.y, q.z};
            const Vector3 n{std::cos((a + b) * .5f), 0, std::sin((a + b) * .5f)};
            triangle(p, r, s, n);
            triangle(p, s, q, n);
            triangle({c.x, r.y, c.z}, s, r, {0, 1, 0});
            triangle({c.x, p.y, c.z}, p, q, {0, -1, 0});
        }
    };
    // 幅広のサファリハット、濃い帽子帯、正面の小さなランプ。
    cylinder({0, 1.485f, .015f}, .405f, .035f, .86f, head, khaki);
    cylinder({0, 1.59f, .015f}, .265f, .20f, .91f, head, khaki);
    cylinder({0, 1.525f, .015f}, .270f, .055f, .91f, head, leather);
    box({0, 1.57f, -.24f}, {.10f, .085f, .035f}, head, {.95f, .83f, .48f, 1});
    // リュック本体、ふた、ポケット、肩紐、上部の寝袋。
    box({0, .74f, .19f}, {.32f, .32f, .21f}, spine, olive);
    box({0, .91f, .20f}, {.35f, .07f, .24f}, spine, leather);
    box({0, .71f, .315f}, {.19f, .16f, .045f}, spine, khaki);
    for (float x : {-.12f, .12f}) {
        box({x, .77f, -.105f}, {.035f, .27f, .035f}, spine, leather);
        box({x, .74f, .325f}, {.028f, .27f, .025f}, spine, leather);
    }
    box({0, .99f, .23f}, {.40f, .10f, .13f}, spine, {.42f, .55f, .48f, 1});
    box({0, .59f, -.02f}, {.32f, .045f, .23f}, joint(":Hips"), leather);
}

// 近傍頂点の重みをならし、関節付近の変形を滑らかにする。
void SkinnedModel::SmoothWeights() {
    for (auto &v : skinnedVertices_) {
        Vector3 pos = {v.position.x, v.position.y, v.position.z};
        int primaryJoint = v.jointIndices[0];

        struct BlendRule {
            int primary, secondary;
            std::optional<float> minimum, maximum;
            float ramp;
            bool spineFirst;
        };
        static constexpr std::array<BlendRule, 2> rules{{
            {1,0,std::nullopt,1.f,.2f,true}, {0,1,.85f,std::nullopt,.1f,false}
        }};
        for (const auto &rule : rules) {
            if (rule.primary == primaryJoint && (!rule.minimum || pos.y > *rule.minimum) &&
                (!rule.maximum || pos.y < *rule.maximum)) {
                const float spineWeight = std::clamp((pos.y - .8f) / rule.ramp, 0.f, 1.f);
                const std::array<float, 2> weights{{1.f - spineWeight, spineWeight}};
                v.jointIndices[0] = rule.primary;
                v.jointIndices[1] = rule.secondary;
                v.weights[0] = weights[rule.spineFirst];
                v.weights[1] = weights[!rule.spineFirst];
                break;
            }
        }
    }
}

// 再生中モーションから関節姿勢とスキニング用の行列を更新する。
void SkinnedModel::Update(DirectXCommon *dxCommon) {
    (void)dxCommon;
    for (size_t i = 0; i < joints_.size(); ++i) {
        if (joints_[i].isQuaternion) {
            joints_[i].localMatrix =
                Math::MakeAffineMatrix(joints_[i].scale, joints_[i].rotationQuat, joints_[i].translation);
        } else {
            joints_[i].localMatrix =
                Math::MakeAffineMatrix(joints_[i].scale, joints_[i].rotation, joints_[i].translation);
        }
        joints_[i].localMatrix = Math::Multiply(joints_[i].localMatrix, joints_[i].externalParentMatrix);

        if (joints_[i].parentIndex == -1) {
            joints_[i].globalMatrix = joints_[i].localMatrix;
        } else {
            int parentIdx = joints_[i].parentIndex;
            joints_[i].globalMatrix = Math::Multiply(joints_[i].localMatrix, joints_[parentIdx].globalMatrix);
        }
    }

    if (mappedPalette_ && !joints_.empty()) {
        for (size_t i = 0; i < joints_.size(); ++i) {
            Matrix4x4 skeletonSpaceMatrix = Math::Multiply(joints_[i].offsetMatrix, joints_[i].globalMatrix);
            if (!IsFiniteMatrix(skeletonSpaceMatrix)) {
                skeletonSpaceMatrix = Math::MakeIdentity4x4();
            }
            Matrix4x4 inverseTranspose = Math::Transpose(Math::Inverse(skeletonSpaceMatrix));
            if (!IsFiniteMatrix(inverseTranspose)) {
                inverseTranspose = Math::MakeIdentity4x4();
            }
            mappedPalette_[i].skeletonSpaceMatrix = skeletonSpaceMatrix;
            mappedPalette_[i].skeletonSpaceInverseTransposeMatrix = inverseTranspose;
        }
    }

    // GPUスキニング使用中はCPUで全頂点を再計算しない。
    // CPU版はGPUバッファを生成できなかった場合だけフォールバックとして動かす。
    if (!useGpuSkinning_) {
        UpdateCpuSkinnedVertices();
    }
}

// 関節行列をGPUへ渡し、コンピュートシェーダーで頂点を変形する。
void SkinnedModel::DispatchSkinning(DirectXCommon *dxCommon) {
    if (!dxCommon || skinnedVertices_.empty()) {
        return;
    }
    if (!useGpuSkinning_ || joints_.empty()) {
        return;
    }

    if (!computeRootSignature_ || !computePipelineState_) {
        CreateComputeSkinningPipeline(dxCommon);
    }
    if (!computeRootSignature_ || !computePipelineState_ || !skinnedVertexBuffer_ || !vertexBuffer_ ||
        !influenceBuffer_ || !jointBuffer_ || !skinningInformationBuffer_) {
        return;
    }

    auto *commandList = dxCommon->GetCommandList();
    TransitionSkinnedVertexBuffer(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

    commandList->SetComputeRootSignature(computeRootSignature_.Get());
    commandList->SetPipelineState(computePipelineState_.Get());
    commandList->SetComputeRootShaderResourceView(0, jointBuffer_->GetGPUVirtualAddress());
    commandList->SetComputeRootShaderResourceView(1, vertexBuffer_->GetGPUVirtualAddress());
    commandList->SetComputeRootShaderResourceView(2, influenceBuffer_->GetGPUVirtualAddress());
    commandList->SetComputeRootUnorderedAccessView(3, skinnedVertexBuffer_->GetGPUVirtualAddress());
    commandList->SetComputeRootConstantBufferView(4, skinningInformationBuffer_->GetGPUVirtualAddress());

    constexpr UINT kNumThreads = 64;
    UINT threadGroupCount = static_cast<UINT>((skinnedVertices_.size() + kNumThreads - 1) / kNumThreads);
    commandList->Dispatch(threadGroupCount, 1, 1);

    // UAVへの書き込みを完了させてから頂点入力として読み取る。
    D3D12_RESOURCE_BARRIER uavBarrier = {};
    uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    uavBarrier.UAV.pResource = skinnedVertexBuffer_.Get();
    commandList->ResourceBarrier(1, &uavBarrier);
    TransitionSkinnedVertexBuffer(commandList, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
}

// 関節行列と重みを使い、CPU側で変形後の頂点を計算する。
void SkinnedModel::UpdateCpuSkinnedVertices() {
    if (!mappedSkinnedVertices_) {
        return;
    }

    for (size_t vertexIndex = 0; vertexIndex < skinnedVertices_.size(); ++vertexIndex) {
        const SkinnedVertexData &source = skinnedVertices_[vertexIndex];
        ModelVertexData &destination = mappedSkinnedVertices_[vertexIndex];
        destination.texcoord = source.texcoord;
        destination.color = source.color;

        if (joints_.empty()) {
            destination.position = source.position;
            destination.normal = source.normal;
            continue;
        }

        Vector3 skinnedPosition = {0.0f, 0.0f, 0.0f};
        Vector3 skinnedNormal = {0.0f, 0.0f, 0.0f};
        float totalWeight = 0.0f;
        const Vector3 sourcePosition = {source.position.x, source.position.y, source.position.z};

        for (int influenceIndex = 0; influenceIndex < 4; ++influenceIndex) {
            const float weight = source.weights[influenceIndex];
            if (weight <= 0.0f) {
                continue;
            }

            const int jointIndex =
                std::clamp(source.jointIndices[influenceIndex], 0, static_cast<int>(joints_.size()) - 1);
            const Matrix4x4 skinningMatrix =
                Math::Multiply(joints_[jointIndex].offsetMatrix, joints_[jointIndex].globalMatrix);
            const Vector3 position = TransformCoord(sourcePosition, skinningMatrix);
            const Matrix4x4 normalMatrix = Math::Transpose(Math::Inverse(skinningMatrix));
            const Vector3 normal = TransformNormal(source.normal, normalMatrix);

            skinnedPosition.x += position.x * weight;
            skinnedPosition.y += position.y * weight;
            skinnedPosition.z += position.z * weight;
            skinnedNormal.x += normal.x * weight;
            skinnedNormal.y += normal.y * weight;
            skinnedNormal.z += normal.z * weight;
            totalWeight += weight;
        }

        if (totalWeight <= 0.0f) {
            destination.position = source.position;
            destination.normal = source.normal;
            continue;
        }

        const float inverseWeight = 1.0f / totalWeight;
        destination.position = {skinnedPosition.x * inverseWeight, skinnedPosition.y * inverseWeight,
                                skinnedPosition.z * inverseWeight, 1.0f};
        destination.normal = Math::Normalize(
            {skinnedNormal.x * inverseWeight, skinnedNormal.y * inverseWeight, skinnedNormal.z * inverseWeight});
    }
}

// モデル描画や変形に使う頂点・定数などのGPUバッファを確保する。
void SkinnedModel::CreateBuffers(DirectXCommon *dxCommon) {
    if (skinnedVertices_.empty()) {
        return;
    }

    if (jointBuffer_) {
        jointBuffer_->Unmap(0, nullptr);
        mappedPalette_ = nullptr;
    }
    if (skinningInformationBuffer_) {
        skinningInformationBuffer_->Unmap(0, nullptr);
        mappedSkinningInformation_ = nullptr;
    }
    if (cpuSkinnedVertexBuffer_ && mappedSkinnedVertices_) {
        cpuSkinnedVertexBuffer_->Unmap(0, nullptr);
        mappedSkinnedVertices_ = nullptr;
    }

    auto device = dxCommon->GetDevice();
    UINT sizeVB = static_cast<UINT>(sizeof(ModelVertexData) * skinnedVertices_.size());
    UINT sizeInfluence = static_cast<UINT>(sizeof(VertexInfluence) * skinnedVertices_.size());

    D3D12_HEAP_PROPERTIES heapProps = {D3D12_HEAP_TYPE_UPLOAD, D3D12_CPU_PAGE_PROPERTY_UNKNOWN,
                                       D3D12_MEMORY_POOL_UNKNOWN, 1, 1};
    D3D12_RESOURCE_DESC resDesc = {};
    resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    resDesc.Width = sizeVB;
    resDesc.Height = 1;
    resDesc.DepthOrArraySize = 1;
    resDesc.MipLevels = 1;
    resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    resDesc.SampleDesc.Count = 1;

    HRESULT hr =
        device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                        nullptr, IID_PPV_ARGS(&vertexBuffer_));

    if (SUCCEEDED(hr)) {
        ModelVertexData *vertMap = nullptr;
        vertexBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&vertMap));
        for (size_t i = 0; i < skinnedVertices_.size(); ++i) {
            vertMap[i].position = skinnedVertices_[i].position;
            vertMap[i].texcoord = skinnedVertices_[i].texcoord;
            vertMap[i].normal = skinnedVertices_[i].normal;
            vertMap[i].color = skinnedVertices_[i].color;
        }
        vertexBuffer_->Unmap(0, nullptr);

        vertexBufferView_.BufferLocation = vertexBuffer_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = sizeVB;
        vertexBufferView_.StrideInBytes = sizeof(ModelVertexData);
    }

    resDesc.Width = sizeInfluence;
    hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                         nullptr, IID_PPV_ARGS(&influenceBuffer_));

    if (SUCCEEDED(hr)) {
        VertexInfluence *influenceMap = nullptr;
        influenceBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&influenceMap));
        for (size_t i = 0; i < skinnedVertices_.size(); ++i) {
            float sanitizedWeights[4] = {};
            float totalWeight = 0.0f;
            for (int influenceIndex = 0; influenceIndex < 4; ++influenceIndex) {
                sanitizedWeights[influenceIndex] = SanitizeWeight(skinnedVertices_[i].weights[influenceIndex]);
                totalWeight += sanitizedWeights[influenceIndex];
            }
            if (totalWeight <= 1.0e-6f) {
                sanitizedWeights[0] = 1.0f;
                totalWeight = 1.0f;
            }

            for (int influenceIndex = 0; influenceIndex < 4; ++influenceIndex) {
                influenceMap[i].weights[influenceIndex] = sanitizedWeights[influenceIndex] / totalWeight;
                // Compute Shaderへ範囲外のボーン番号を渡すとDevice Hungになる。
                // 読み込み元が壊れていても必ず有効なパレット番号へ収める。
                const int maximumJointIndex = (std::max)(0, static_cast<int>(joints_.size()) - 1);
                influenceMap[i].jointIndices[influenceIndex] =
                    std::clamp(skinnedVertices_[i].jointIndices[influenceIndex], 0, maximumJointIndex);
            }
        }
        influenceBuffer_->Unmap(0, nullptr);

        influenceBufferView_.BufferLocation = influenceBuffer_->GetGPUVirtualAddress();
        influenceBufferView_.SizeInBytes = sizeInfluence;
        influenceBufferView_.StrideInBytes = sizeof(VertexInfluence);
    }

    // Create matrix palette buffer.
    if (!joints_.empty()) {
        UINT sizeJoints = static_cast<UINT>(sizeof(WellForGPU) * joints_.size());
        resDesc.Width = sizeJoints;
        HRESULT paletteHr =
            device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
                                            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&jointBuffer_));
        if (SUCCEEDED(paletteHr)) {
            jointBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedPalette_));
            for (size_t i = 0; i < joints_.size(); ++i) {
                mappedPalette_[i].skeletonSpaceMatrix = Math::MakeIdentity4x4();
                mappedPalette_[i].skeletonSpaceInverseTransposeMatrix = Math::MakeIdentity4x4();
            }
        }
    }

    // CPU版はGPU版とは別のUploadバッファへ保持し、障害時の比較基準として残す。
    D3D12_RESOURCE_DESC cpuSkinnedVertexDesc = resDesc;
    cpuSkinnedVertexDesc.Width = sizeVB;
    cpuSkinnedVertexDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &cpuSkinnedVertexDesc,
                                         D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_PPV_ARGS(&cpuSkinnedVertexBuffer_));

    if (SUCCEEDED(hr)) {
        hr = cpuSkinnedVertexBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedSkinnedVertices_));
    }
    if (SUCCEEDED(hr) && mappedSkinnedVertices_) {
        cpuSkinnedVertexBufferView_.BufferLocation = cpuSkinnedVertexBuffer_->GetGPUVirtualAddress();
        cpuSkinnedVertexBufferView_.SizeInBytes = sizeVB;
        cpuSkinnedVertexBufferView_.StrideInBytes = sizeof(ModelVertexData);
        UpdateCpuSkinnedVertices();
    }

    // Compute Shaderが書き込むGPU専用頂点バッファ。
    D3D12_HEAP_PROPERTIES defaultHeapProps = {};
    defaultHeapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
    defaultHeapProps.CreationNodeMask = 1;
    defaultHeapProps.VisibleNodeMask = 1;

    D3D12_RESOURCE_DESC gpuSkinnedVertexDesc = resDesc;
    gpuSkinnedVertexDesc.Width = sizeVB;
    gpuSkinnedVertexDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    hr = device->CreateCommittedResource(&defaultHeapProps, D3D12_HEAP_FLAG_NONE, &gpuSkinnedVertexDesc,
                                         D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr,
                                         IID_PPV_ARGS(&skinnedVertexBuffer_));
    if (SUCCEEDED(hr)) {
        skinnedVertexBufferState_ = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
        skinnedVertexBufferView_.BufferLocation = skinnedVertexBuffer_->GetGPUVirtualAddress();
        skinnedVertexBufferView_.SizeInBytes = sizeVB;
        skinnedVertexBufferView_.StrideInBytes = sizeof(ModelVertexData);
    } else {
        useGpuSkinning_ = false;
    }

    D3D12_RESOURCE_DESC skinningInfoDesc = resDesc;
    skinningInfoDesc.Width = (sizeof(SkinningInformationForGPU) + 0xff) & ~0xff;
    skinningInfoDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
    hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &skinningInfoDesc,
                                         D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                         IID_PPV_ARGS(&skinningInformationBuffer_));

    if (SUCCEEDED(hr)) {
        skinningInformationBuffer_->Map(0, nullptr, reinterpret_cast<void **>(&mappedSkinningInformation_));
        mappedSkinningInformation_->numVertices = static_cast<uint32_t>(skinnedVertices_.size());
        mappedSkinningInformation_->numJoints = static_cast<uint32_t>(joints_.size());
    }

    if (useGpuSkinning_ && !joints_.empty()) {
        CreateComputeSkinningPipeline(dxCommon);
    }
}

// GPUでスキニングを計算するシェーダーと実行設定を作成する。
void SkinnedModel::CreateComputeSkinningPipeline(DirectXCommon *dxCommon) {
    if (!dxCommon || computeRootSignature_ || computePipelineState_) {
        return;
    }

    auto *device = dxCommon->GetDevice();

    D3D12_ROOT_PARAMETER rootParameters[5] = {};
    rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    rootParameters[0].Descriptor.ShaderRegister = 0;
    rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    rootParameters[1].Descriptor.ShaderRegister = 1;
    rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    rootParameters[2].Descriptor.ShaderRegister = 2;
    rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
    rootParameters[3].Descriptor.ShaderRegister = 0;
    rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParameters[4].Descriptor.ShaderRegister = 0;
    rootParameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
    rootSignatureDesc.NumParameters = _countof(rootParameters);
    rootSignatureDesc.pParameters = rootParameters;

    Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
    HRESULT hr =
        D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
    if (FAILED(hr)) {
        if (errorBlob) {
            OutputDebugStringA(static_cast<const char *>(errorBlob->GetBufferPointer()));
        }
        assert(false);
        return;
    }

    hr = device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(),
                                     IID_PPV_ARGS(&computeRootSignature_));
    assert(SUCCEEDED(hr));

    auto csBlob = dxCommon->CompileShader(L"Resources/shaders/hlsl/Skinning.CS.hlsl", L"cs_6_0");
    assert(csBlob);

    D3D12_COMPUTE_PIPELINE_STATE_DESC computePipelineStateDesc = {};
    computePipelineStateDesc.pRootSignature = computeRootSignature_.Get();
    computePipelineStateDesc.CS = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};

    hr = device->CreateComputePipelineState(&computePipelineStateDesc, IID_PPV_ARGS(&computePipelineState_));
    assert(SUCCEEDED(hr));
}

// 変形頂点バッファを、計算用または描画用の状態へ切り替える。
void SkinnedModel::TransitionSkinnedVertexBuffer(ID3D12GraphicsCommandList *commandList,
                                                 D3D12_RESOURCE_STATES stateAfter) {
    if (!commandList || !skinnedVertexBuffer_ || skinnedVertexBufferState_ == stateAfter) {
        return;
    }

    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = skinnedVertexBuffer_.Get();
    barrier.Transition.StateBefore = skinnedVertexBufferState_;
    barrier.Transition.StateAfter = stateAfter;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);

    skinnedVertexBufferState_ = stateAfter;
}
