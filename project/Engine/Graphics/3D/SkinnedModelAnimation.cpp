#define NOMINMAX
#include "SkinnedModel.h"
#include "MotionSampler.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cctype>
#include <fstream>
#include <filesystem>
#include "json.hpp"

using json = nlohmann::json;
namespace {
json ToJson(const Vector3 &value) {
    return json::array({value.x, value.y, value.z});
}

json ToJson(const Quaternion &value) {
    return json::array({value.x, value.y, value.z, value.w});
}

// 配列から3成分の値を取り出し、欠損時は既定値で補う。
Vector3 ReadVector3(const json &value, const Vector3 &fallback) {
    if (!value.is_array() || value.size() < 3) {
        return fallback;
    }
    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
}

// 配列から回転クォータニオンを読み、利用可能な値へ整える。
Quaternion ReadQuaternion(const json &value, const Quaternion &fallback) {
    if (!value.is_array() || value.size() < 4) {
        return fallback;
    }
    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>(), value.at(3).get<float>()};
}

void SortKeyframes(JointAnimation &animation) {
    std::sort(animation.keyframes.begin(), animation.keyframes.end(),
              [](const JointKeyframe &a, const JointKeyframe &b) { return a.time < b.time; });
}

float Clamp01(float value) {
    return std::max(0.0f, std::min(1.0f, value));
}

float LerpFloat(float start, float end, float rate) {
    return start + (end - start) * rate;
}

Vector3 LerpVector3(const Vector3 &start, const Vector3 &end, float rate) {
    return {LerpFloat(start.x, end.x, rate), LerpFloat(start.y, end.y, rate), LerpFloat(start.z, end.z, rate)};
}

// 関節の基準姿勢から、アニメーションの初期キーフレームを作る。
JointKeyframe MakeRestKeyframe(const Joint &joint) {
    JointKeyframe pose;
    pose.translation = joint.restTranslation;
    pose.rotation = joint.restRotation;
    pose.scale = joint.restScale;
    pose.rotationQuat = joint.restRotationQuat;
    pose.isQuaternion = joint.restIsQuaternion;
    return pose;
}

// モーション名が候補語のいずれかを含むか調べる。
bool MotionNameContainsAny(const MotionData &motion, const std::vector<std::string> &hints) {
    std::string name = motion.name;
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    for (const auto &hint : hints) {
        if (name.find(hint) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// 名前の候補語を使い、用途に合うモーションを探す。
int FindMotionIndexByHints(const std::vector<MotionData> &motions, const std::vector<std::string> &hints) {
    for (size_t i = 0; i < motions.size(); ++i) {
        if (MotionNameContainsAny(motions[i], hints)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 関節名が候補語のいずれかを含むか調べる。
bool JointNameContainsAny(const Joint &joint, const std::vector<std::string> &hints) {
    std::string name = joint.name;
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    for (const auto &hint : hints) {
        if (name.find(hint) != std::string::npos) {
            return true;
        }
    }
    return false;
}

// 名前の候補語を使い、操作対象の関節を探す。
int FindJointIndexByHints(const std::vector<Joint> &joints, const std::vector<std::string> &hints) {
    for (size_t i = 0; i < joints.size(); ++i) {
        if (JointNameContainsAny(joints[i], hints)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// スケルトンの基準姿勢を保つモーションを作る。
MotionData CreateRestMotion(const std::vector<Joint> &joints, const std::string &name, float duration) {
    MotionData motion;
    motion.name = name;
    motion.duration = duration;
    motion.jointAnimations.resize(joints.size());

    for (size_t i = 0; i < joints.size(); ++i) {
        motion.jointAnimations[i].name = joints[i].name;
        JointKeyframe pose = MakeRestKeyframe(joints[i]);
        pose.time = 0.0f;
        motion.jointAnimations[i].keyframes.push_back(pose);

        pose.time = duration;
        motion.jointAnimations[i].keyframes.push_back(pose);
    }

    return motion;
}

// キーフレームの回転へ、指定したオイラー角の補正を加える。
void AddEulerOffset(MotionData &motion, int jointIndex, size_t keyIndex, const Vector3 &offset) {
    if (jointIndex < 0 || jointIndex >= static_cast<int>(motion.jointAnimations.size())) {
        return;
    }
    auto &keyframes = motion.jointAnimations[static_cast<size_t>(jointIndex)].keyframes;
    if (keyIndex >= keyframes.size()) {
        return;
    }

    auto &pose = keyframes[keyIndex];
    pose.rotation.x += offset.x;
    pose.rotation.y += offset.y;
    pose.rotation.z += offset.z;
    pose.rotationQuat = Math::MakeQuaternionFromEuler(pose.rotation);
    pose.isQuaternion = false;
}

// キーフレームの位置へ、指定した移動量を加える。
void AddTranslationOffset(MotionData &motion, int jointIndex, size_t keyIndex, const Vector3 &offset) {
    if (jointIndex < 0 || jointIndex >= static_cast<int>(motion.jointAnimations.size())) {
        return;
    }
    auto &keyframes = motion.jointAnimations[static_cast<size_t>(jointIndex)].keyframes;
    if (keyIndex >= keyframes.size()) {
        return;
    }

    keyframes[keyIndex].translation.x += offset.x;
    keyframes[keyIndex].translation.y += offset.y;
    keyframes[keyIndex].translation.z += offset.z;
}
}

// 動作確認用の関節回転を与え、スキニング結果を確認できるようにする。
void SkinnedModel::ApplyTestAnimation(float time, float speed) {
    float t = time * speed;
    joints_[0].rotation.z = std::sin(t) * 0.02f;
    joints_[0].translation.y = 0.8f + std::sin(t * 2.0f) * 0.02f;
    joints_[1].rotation.y = std::sin(t) * 0.05f;
    joints_[9].rotation.x = std::sin(t) * 0.4f;
    joints_[12].rotation.x = -std::sin(t) * 0.4f;
    joints_[10].rotation.x = (std::sin(t + 1.5f) + 1.0f) * 0.3f;
    joints_[13].rotation.x = (-std::sin(t + 1.5f) + 1.0f) * 0.3f;
    joints_[3].rotation.x = -std::sin(t) * 0.3f;
    joints_[6].rotation.x = std::sin(t) * 0.3f;
    joints_[4].rotation.x = (std::sin(t - 1.0f) - 1.0f) * 0.2f;
    joints_[7].rotation.x = (-std::sin(t - 1.0f) - 1.0f) * 0.2f;
}
// 指定時刻の姿勢を関節へ反映する。区間探索はMotionSamplingへ集約する。
void SkinnedModel::ApplyMotion(float time) {
    const auto &motion = MutableMotionData();
    if (motion.jointAnimations.empty()) {
        return;
    }
    const float loopedTime = MotionSampling::LoopTime(time, motion.duration);
    for (size_t index = 0; index < joints_.size(); ++index) {
        auto &joint = joints_[index];
        if (index >= motion.jointAnimations.size() || motion.jointAnimations[index].keyframes.empty()) {
            if (!restPoseCaptured_) {
                continue;
            }
        }
        const auto pose = MotionSampling::SampleJoint(motion, joint, index, loopedTime);
        joint.translation = pose.translation;
        joint.rotation = pose.rotation;
        joint.scale = pose.scale;
        joint.rotationQuat = pose.rotationQuat;
        joint.isQuaternion = pose.isQuaternion;
    }
}

// 2つのモーションの姿勢を混ぜ、切り替え時の急変を抑える。
void SkinnedModel::ApplyMotionBlend(int fromMotionIndex, int toMotionIndex, float time, float blendRate) {
    if (motions_.empty()) {
        return;
    }
    if (fromMotionIndex < 0 || fromMotionIndex >= static_cast<int>(motions_.size()) || toMotionIndex < 0 ||
        toMotionIndex >= static_cast<int>(motions_.size())) {
        ApplyMotion(time);
        return;
    }

    float rate = Clamp01(blendRate);
    const auto &fromMotion = motions_[static_cast<size_t>(fromMotionIndex)];
    const auto &toMotion = motions_[static_cast<size_t>(toMotionIndex)];
    const float fromTime = MotionSampling::LoopTime(time, fromMotion.duration);
    const float toTime = MotionSampling::LoopTime(time, toMotion.duration);

    // Translation/Scale are linearly blended. Rotation uses Slerp after converting Euler poses to quaternions.
    for (size_t jointIndex = 0; jointIndex < joints_.size(); ++jointIndex) {
        const auto poseA = MotionSampling::SampleJoint(fromMotion, joints_[jointIndex], jointIndex, fromTime);
        const auto poseB = MotionSampling::SampleJoint(toMotion, joints_[jointIndex], jointIndex, toTime);
        auto &joint = joints_[jointIndex];

        joint.translation = LerpVector3(poseA.translation, poseB.translation, rate);
        joint.scale = LerpVector3(poseA.scale, poseB.scale, rate);

        Quaternion rotA = poseA.isQuaternion ? poseA.rotationQuat : Math::MakeQuaternionFromEuler(poseA.rotation);
        Quaternion rotB = poseB.isQuaternion ? poseB.rotationQuat : Math::MakeQuaternionFromEuler(poseB.rotation);
        joint.rotationQuat = Math::Slerp(rotA, rotB, rate);
        joint.rotation = Math::ToEuler(joint.rotationQuat);
        joint.isQuaternion = true;
    }
}

// 歩行の周期に合わせた関節キーフレームを生成する。
void SkinnedModel::GenerateWalkPreset() {
    ClearKeyframes();

    // 2.0秒のアニメーションを0.1秒刻み(計21キーフレーム)で生成
    MutableMotionData().duration = 2.0f;
    float step = 0.1f;

    // 一時的にポーズを退避
    std::vector<Vector3> origTrans(joints_.size());
    std::vector<Vector3> origRot(joints_.size());
    std::vector<Vector3> origScale(joints_.size());
    for (size_t i = 0; i < joints_.size(); ++i) {
        origTrans[i] = joints_[i].translation;
        origRot[i] = joints_[i].rotation;
        origScale[i] = joints_[i].scale;
    }

    for (float t = 0.0f; t <= 2.0f + 1e-4f; t += step) {
        // テスト用歩行アニメーションのロジックを適用してポーズを計算
        // 2.0秒で1サイクル(周期 2 * PI)にするため、スピードを調節する
        // スピード speed = PI (t = 2.0秒のとき、入力値 = 2.0 * PI となる)
        ApplyTestAnimation(t, 3.14159265f);

        // その瞬間のポーズをキーフレームとして記録
        AddKeyframe(t);
    }

    // 元のポーズ(初期状態)を復元
    for (size_t i = 0; i < joints_.size(); ++i) {
        joints_[i].translation = origTrans[i];
        joints_[i].rotation = origRot[i];
        joints_[i].scale = origScale[i];
    }
}

// 走行の周期に合わせた関節キーフレームを生成する。
void SkinnedModel::GenerateRunPreset() {
    ClearKeyframes();

    // 小走り。1サイクル1.0秒の素早いループが綺麗
    MutableMotionData().duration = 1.0f;
    float step = 0.05f; // 1.0秒間を0.05秒刻み(合計21キーフレーム)で生成

    // 一時的にポーズを退避
    std::vector<Vector3> origTrans(joints_.size());
    std::vector<Vector3> origRot(joints_.size());
    std::vector<Vector3> origScale(joints_.size());
    for (size_t i = 0; i < joints_.size(); ++i) {
        origTrans[i] = joints_[i].translation;
        origRot[i] = joints_[i].rotation;
        origScale[i] = joints_[i].scale;
    }

    for (float t = 0.0f; t <= 1.0f + 1e-4f; t += step) {
        // 1.0秒で1サイクル(周期 2 * PI)にするため、スピードは 2.0 * PI
        float angle = t * 2.0f * 3.14159265f;

        ResetPose(); // Tポーズからスタート

        // --- 小走りロジック ---
        // 1. 骨盤 (腰) の上下運動(走る際の弾み) と左右のひねり
        joints_[0].translation.y = 0.76f + std::abs(std::sin(angle * 2.0f)) * 0.06f;
        joints_[0].rotation.y = std::sin(angle) * 0.1f;
        joints_[0].rotation.z = std::sin(angle) * 0.05f;

        // 2. 脊椎 (胸) の前傾姿勢(走る時は前につんのめる)
        joints_[1].rotation.x = 0.18f;                    // 前傾
        joints_[1].rotation.y = -std::sin(angle) * 0.08f; // 上半身のひねり

        // 3. 足(太ももと膝)
        // 左太もも(9), 左膝(10) | 右太もも(12), 右膝(13)
        joints_[9].rotation.x = std::sin(angle) * 0.7f;
        joints_[12].rotation.x = -std::sin(angle) * 0.7f;

        // 膝は後ろにのみ大きく曲がる(走る時のキックと引きつけ)
        joints_[10].rotation.x = (std::sin(angle + 1.57f) + 1.0f) * 0.55f;
        joints_[13].rotation.x = (-std::sin(angle + 1.57f) + 1.0f) * 0.55f;

        // 4. 腕(肩と肘)
        // 左肩(3), 左肘(4) | 右肩(6), 右肘(7)
        // 腕を大きく前後に振り、肘は90度近くに固定したまま振る
        joints_[3].rotation.x = -std::sin(angle) * 0.7f;
        joints_[6].rotation.x = std::sin(angle) * 0.7f;

        // 肘は90度(約1.3ラジアン)曲げて固定気味にする
        joints_[4].rotation.z = -1.3f - std::sin(angle) * 0.15f;
        joints_[7].rotation.z = 1.3f + std::sin(angle) * 0.15f;

        // 首を少し前に向ける
        joints_[2].rotation.x = -0.1f;

        // その瞬間のポーズをキーフレームとして記録
        AddKeyframe(t);
    }

    // 元のポーズ(初期状態)を復元
    for (size_t i = 0; i < joints_.size(); ++i) {
        joints_[i].translation = origTrans[i];
        joints_[i].rotation = origRot[i];
        joints_[i].scale = origScale[i];
    }
}

// 基準姿勢から星を掲げるモーションを作り、同名の既存モーションは再利用する。
void SkinnedModel::GenerateStarGetPreset() {
    for (int i = 0; i < static_cast<int>(motions_.size()); ++i) {
        if (motions_[i].name == "StarGet") {
            activeMotionIndex_ = i;
            return;
        }
    }
    auto motion = CreateRestMotion(joints_, "StarGet", 4.0f);
    for (auto &animation : motion.jointAnimations) {
        const auto rest = animation.keyframes.front();
        animation.keyframes.clear();
        for (float time : {0.0f, .22f, .72f, 1.0f, 4.0f}) {
            auto key = rest;
            key.time = time;
            animation.keyframes.push_back(key);
        }
    }
    // 親の姿勢も含めて腕の向きを決め、左右の腕に専用の決めポーズを与える。
    auto aim = [&](int index, Vector3 direction) {
        if (index < 0) {
            return;
        }
        direction = Math::Normalize(direction);
        Matrix4x4 parent = Math::MakeIdentity4x4();
        for (int ancestor = joints_[index].parentIndex; ancestor >= 0; ancestor = joints_[ancestor].parentIndex) {
            const auto &pose = motion.jointAnimations[ancestor].keyframes.back();
            const auto local = pose.isQuaternion
                                   ? Math::MakeAffineMatrix(pose.scale, pose.rotationQuat, pose.translation)
                                   : Math::MakeAffineMatrix(pose.scale, pose.rotation, pose.translation);
            parent = Math::Multiply(parent, Math::Multiply(local, joints_[ancestor].externalParentMatrix));
        }
        float best = -3;
        Vector3 chosen{};
        const auto &arm = joints_[index];
        for (int x = -16; x <= 16; ++x) {
            for (int z = -16; z <= 16; ++z) {
                const Vector3 offset{x * .19634954f, 0, z * .19634954f};
                const Vector3 rotation{arm.restRotation.x + offset.x, arm.restRotation.y,
                                       arm.restRotation.z + offset.z};
                const auto global =
                    Math::Multiply(Math::Multiply(Math::MakeAffineMatrix(arm.restScale, rotation, arm.restTranslation),
                                                  arm.externalParentMatrix),
                                   parent);
                const Vector3 axis = Math::Normalize({global.m[1][0], global.m[1][1], global.m[1][2]});
                const float score = axis.x * direction.x + axis.y * direction.y + axis.z * direction.z -
                                    .001f * (std::abs(offset.x) + std::abs(offset.z));
                if (score > best) {
                    best = score;
                    chosen = offset;
                }
            }
        }
        for (int k = 1; k < 5; ++k) {
            const float blend = k == 1 ? .15f : 1.0f;
            AddEulerOffset(motion, index, k, {chosen.x * blend, 0, chosen.z * blend});
        }
    };
    // 上腕を外側へ開いてから肘を上げ、手が頭の輪郭へ入り込まないようにする。
    aim(FindJointIndexByHints(joints_, {"rightarm", "right_arm"}), {-.90f, .43f, -.05f});
    aim(FindJointIndexByHints(joints_, {"rightforearm", "right_forearm"}), {-.40f, .90f, -.12f});
    aim(FindJointIndexByHints(joints_, {"leftarm", "left_arm"}), {.24f, -.96f, -.10f});
    aim(FindJointIndexByHints(joints_, {"leftforearm", "left_forearm"}), {.20f, -.95f, -.20f});
    motions_.push_back(std::move(motion));
    activeMotionIndex_ = static_cast<int>(motions_.size()) - 1;
}

// 踏み込み・蹴り上げ・空中・着地の姿勢から、通常ジャンプのモーションを作る。
void SkinnedModel::GenerateJumpPreset() {
    if (motions_.empty()) {
        motions_.push_back(MotionData{"Jump", 0.8f, {}});
        activeMotionIndex_ = 0;
    }

    MotionData jumpMotion = CreateRestMotion(joints_, "Jump", 0.8f);
    const int hips = FindJointIndexByHints(joints_, {"hips", "pelvis"});
    const int spine = FindJointIndexByHints(joints_, {"spine"});
    const int head = FindJointIndexByHints(joints_, {"head"});
    const int leftArm = FindJointIndexByHints(joints_, {"leftarm", "left_arm", "leftshoulder", "left shoulder"});
    const int rightArm = FindJointIndexByHints(joints_, {"rightarm", "right_arm", "rightshoulder", "right shoulder"});
    const int leftForeArm = FindJointIndexByHints(joints_, {"leftforearm", "left_forearm", "leftelbow", "left elbow"});
    const int rightForeArm =
        FindJointIndexByHints(joints_, {"rightforearm", "right_forearm", "rightelbow", "right elbow"});
    const int leftUpLeg = FindJointIndexByHints(joints_, {"leftupleg", "left_up_leg", "lefthip", "left hip"});
    const int rightUpLeg = FindJointIndexByHints(joints_, {"rightupleg", "right_up_leg", "righthip", "right hip"});
    const int leftLeg = FindJointIndexByHints(joints_, {"leftleg", "left_leg", "leftknee", "left knee"});
    const int rightLeg = FindJointIndexByHints(joints_, {"rightleg", "right_leg", "rightknee", "right knee"});

    const float times[] = {0.0f, 0.12f, 0.28f, 0.55f, 0.8f};
    for (auto &jointAnimation : jumpMotion.jointAnimations) {
        if (jointAnimation.keyframes.empty()) {
            continue;
        }

        const JointKeyframe rest = jointAnimation.keyframes.front();
        jointAnimation.keyframes.clear();
        for (float time : times) {
            JointKeyframe key = rest;
            key.time = time;
            jointAnimation.keyframes.push_back(key);
        }
    }

    // 0: 通常姿勢、1: 踏み込み、2: 蹴り上げ、3: 空中、4: 着地戻り。
    AddTranslationOffset(jumpMotion, hips, 1, {0.0f, -0.08f, 0.0f});
    AddTranslationOffset(jumpMotion, hips, 2, {0.0f, 0.10f, 0.0f});
    AddTranslationOffset(jumpMotion, hips, 3, {0.0f, 0.04f, 0.0f});

    AddEulerOffset(jumpMotion, spine, 1, {0.20f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, spine, 2, {-0.10f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, spine, 3, {0.10f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, head, 1, {-0.06f, 0.0f, 0.0f});

    AddEulerOffset(jumpMotion, leftArm, 1, {-0.45f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightArm, 1, {-0.45f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, leftArm, 2, {0.85f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightArm, 2, {0.85f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, leftArm, 3, {0.45f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightArm, 3, {0.45f, 0.0f, 0.0f});

    AddEulerOffset(jumpMotion, leftForeArm, 2, {0.35f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightForeArm, 2, {0.35f, 0.0f, 0.0f});

    AddEulerOffset(jumpMotion, leftUpLeg, 1, {0.55f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightUpLeg, 1, {0.55f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, leftLeg, 1, {-0.55f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightLeg, 1, {-0.55f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, leftUpLeg, 3, {0.22f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightUpLeg, 3, {0.22f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, leftLeg, 3, {-0.25f, 0.0f, 0.0f});
    AddEulerOffset(jumpMotion, rightLeg, 3, {-0.25f, 0.0f, 0.0f});

    MutableMotionData() = jumpMotion;
}

// プレイヤー用の歩行・走行・跳躍モーションが不足している場合に補う。
void SkinnedModel::EnsureDefaultPlayerMotions() {
    if (joints_.empty()) {
        return;
    }

    const int previousActiveMotion = activeMotionIndex_;

    if (motions_.size() == 1 && FindMotionIndexByHints(motions_, {"idle", "wait", "stand", "walk", "run", "sprint",
                                                                  "jump", "air", "fall", "climb", "ladder"}) < 0) {
        motions_.front().name = "Walk";
    }

    if (FindMotionIndexByHints(motions_, {"idle", "wait", "stand"}) < 0) {
        motions_.push_back(CreateRestMotion(joints_, "Idle", 1.0f));
    }

    int walkIndex = FindMotionIndexByHints(motions_, {"walk"});
    if (walkIndex < 0 && !motions_.empty()) {
        walkIndex = 0;
    }

    if (FindMotionIndexByHints(motions_, {"run", "sprint"}) < 0 && walkIndex >= 0) {
        MotionData runMotion = motions_[static_cast<size_t>(walkIndex)];
        runMotion.name = "Run";
        const float sourceDuration = std::max(0.001f, runMotion.duration);
        const float targetDuration = std::max(0.35f, sourceDuration * 0.55f);
        const float timeScale = targetDuration / sourceDuration;
        runMotion.duration = targetDuration;
        for (auto &jointAnimation : runMotion.jointAnimations) {
            for (auto &keyframe : jointAnimation.keyframes) {
                keyframe.time *= timeScale;
            }
        }
        motions_.push_back(runMotion);
    }

    if (FindMotionIndexByHints(motions_, {"jump", "air", "fall"}) < 0) {
        motions_.push_back(MotionData{"Jump", 0.8f, {}});
        activeMotionIndex_ = static_cast<int>(motions_.size()) - 1;
        GenerateJumpPreset();
    }

    if (previousActiveMotion >= 0 && previousActiveMotion < static_cast<int>(motions_.size())) {
        activeMotionIndex_ = previousActiveMotion;
    } else {
        int idleIndex = FindMotionIndexByHints(motions_, {"idle", "wait", "stand"});
        activeMotionIndex_ = idleIndex >= 0 ? idleIndex : 0;
    }
}

// モーション内の最終キーフレームから再生時間を求める。
float SkinnedModel::GetMotionDuration() const {
    if (activeMotionIndex_ >= 0 && activeMotionIndex_ < static_cast<int>(motions_.size())) {
        const float duration = motions_[activeMotionIndex_].duration;
        if (std::isfinite(duration) && duration > 0.0f) {
            return duration;
        }
    }
    return 2.0f;
}

void SkinnedModel::SetMotionDuration(float duration) {
    MutableMotionData().duration = duration;
}

void SkinnedModel::ClearKeyframes() {
    MutableMotionData().jointAnimations.clear();
}

// 対象関節のアニメーションへキーフレームを追加する。
void SkinnedModel::AddKeyframe(float time) {
    auto &motionData = MutableMotionData();

    if (motionData.jointAnimations.empty()) {
        motionData.jointAnimations.resize(joints_.size());
        for (size_t i = 0; i < joints_.size(); ++i) {
            motionData.jointAnimations[i].name = joints_[i].name;
        }
    }
    for (size_t i = 0; i < joints_.size(); ++i) {
        if (i >= motionData.jointAnimations.size()) {
            motionData.jointAnimations.resize(joints_.size());
        }
        JointAnimation &jointAnimation = motionData.jointAnimations[i];
        if (jointAnimation.name.empty()) {
            jointAnimation.name = joints_[i].name;
        }

        JointKeyframe kf;
        kf.time = time;
        kf.translation = joints_[i].translation;
        kf.rotation = joints_[i].rotation;
        kf.scale = joints_[i].scale;
        kf.rotationQuat = joints_[i].rotationQuat;
        kf.isQuaternion = joints_[i].isQuaternion;

        auto existing =
            std::find_if(jointAnimation.keyframes.begin(), jointAnimation.keyframes.end(),
                         [time](const JointKeyframe &item) { return std::abs(item.time - time) < 1.0e-4f; });
        if (existing != jointAnimation.keyframes.end()) {
            *existing = kf;
        } else {
            jointAnimation.keyframes.push_back(kf);
        }
        SortKeyframes(jointAnimation);
    }
}

// 関節ごとのキーフレームをファイルへ保存する。
bool SkinnedModel::SaveMotion(const std::string &filePath) {
    try {
        const MotionData &motionData = MutableMotionData();

        std::filesystem::path outputPath(filePath);
        if (outputPath.has_parent_path()) {
            std::filesystem::create_directories(outputPath.parent_path());
        }

        json root;
        root["version"] = 1;
        root["type"] = "CG2Motion";
        root["modelName"] = name_;
        root["motion"]["name"] = motionData.name;
        root["motion"]["duration"] = motionData.duration;
        root["motion"]["active"] = activeMotionIndex_;

        json jointsJson = json::array();
        for (const auto &joint : joints_) {
            jointsJson.push_back({{"name", joint.name}, {"parent", joint.parentIndex}});
        }
        root["skeleton"]["joints"] = jointsJson;

        json animationsJson = json::array();
        for (const auto &jointAnimation : motionData.jointAnimations) {
            json jointJson;
            jointJson["name"] = jointAnimation.name;
            jointJson["keyframes"] = json::array();

            for (const auto &keyframe : jointAnimation.keyframes) {
                jointJson["keyframes"].push_back({{"time", keyframe.time},
                                                  {"translation", ToJson(keyframe.translation)},
                                                  {"rotation", ToJson(keyframe.rotation)},
                                                  {"scale", ToJson(keyframe.scale)},
                                                  {"rotationQuat", ToJson(keyframe.rotationQuat)},
                                                  {"isQuaternion", keyframe.isQuaternion}});
            }
            animationsJson.push_back(jointJson);
        }
        root["motion"]["joints"] = animationsJson;

        std::ofstream file(filePath);
        if (!file.is_open()) {
            OutputDebugStringA(("Failed to open motion file for write: " + filePath + "\n").c_str());
            return false;
        }

        file << root.dump(4);
        return true;
    } catch (const std::exception &e) {
        OutputDebugStringA(("SaveMotion failed: " + std::string(e.what()) + "\n").c_str());
        return false;
    }
}

// 保存済みのモーションを読み、関節アニメーションへ復元する。
bool SkinnedModel::LoadMotion(const std::string &filePath) {
    try {
        std::ifstream file(filePath);
        if (!file.is_open()) {
            OutputDebugStringA(("Failed to open motion file for read: " + filePath + "\n").c_str());
            return false;
        }

        json root;
        file >> root;

        const json &motionJson = root.contains("motion") ? root.at("motion") : root;

        MotionData loadedMotion;
        loadedMotion.name = motionJson.value("name", std::filesystem::path(filePath).stem().string());
        loadedMotion.duration = motionJson.value("duration", 2.0f);
        loadedMotion.jointAnimations.resize(joints_.size());
        for (size_t i = 0; i < joints_.size(); ++i) {
            loadedMotion.jointAnimations[i].name = joints_[i].name;
        }

        if (motionJson.contains("joints") && motionJson.at("joints").is_array()) {
            for (const auto &jointJson : motionJson.at("joints")) {
                std::string jointName = jointJson.value("name", "");
                auto jointIt = jointIndexMap_.find(jointName);
                if (jointIt == jointIndexMap_.end()) {
                    continue;
                }

                int jointIndex = jointIt->second;
                if (jointIndex < 0 || jointIndex >= static_cast<int>(loadedMotion.jointAnimations.size())) {
                    continue;
                }

                JointAnimation &jointAnimation = loadedMotion.jointAnimations[static_cast<size_t>(jointIndex)];
                jointAnimation.name = jointName;
                jointAnimation.keyframes.clear();

                if (!jointJson.contains("keyframes") || !jointJson.at("keyframes").is_array()) {
                    continue;
                }

                for (const auto &keyframeJson : jointJson.at("keyframes")) {
                    JointKeyframe keyframe;
                    keyframe.time = keyframeJson.value("time", 0.0f);
                    keyframe.translation = ReadVector3(keyframeJson.value("translation", json::array()),
                                                       joints_[static_cast<size_t>(jointIndex)].translation);
                    keyframe.rotation = ReadVector3(keyframeJson.value("rotation", json::array()),
                                                    joints_[static_cast<size_t>(jointIndex)].rotation);
                    keyframe.scale = ReadVector3(keyframeJson.value("scale", json::array()),
                                                 joints_[static_cast<size_t>(jointIndex)].scale);
                    keyframe.rotationQuat = ReadQuaternion(keyframeJson.value("rotationQuat", json::array()),
                                                           joints_[static_cast<size_t>(jointIndex)].rotationQuat);
                    keyframe.isQuaternion = keyframeJson.value("isQuaternion", false);
                    jointAnimation.keyframes.push_back(keyframe);
                }
                SortKeyframes(jointAnimation);
            }
        }

        if (motions_.empty()) {
            motions_.push_back(loadedMotion);
            activeMotionIndex_ = 0;
        } else if (activeMotionIndex_ >= 0 && activeMotionIndex_ < static_cast<int>(motions_.size())) {
            motions_[static_cast<size_t>(activeMotionIndex_)] = loadedMotion;
        } else {
            motions_.push_back(loadedMotion);
            activeMotionIndex_ = static_cast<int>(motions_.size()) - 1;
        }

        ApplyMotion(0.0f);
        return true;
    } catch (const std::exception &e) {
        OutputDebugStringA(("LoadMotion failed: " + std::string(e.what()) + "\n").c_str());
        return false;
    }
}

// 指定モーションの編集可能なデータを取得する。
MotionData &SkinnedModel::MutableMotionData() {
    if (motions_.empty()) {
        motions_.push_back(MotionData{"Motion_0", 2.0f, {}});
        activeMotionIndex_ = 0;
    }
    if (activeMotionIndex_ < 0 || activeMotionIndex_ >= static_cast<int>(motions_.size())) {
        activeMotionIndex_ = 0;
    }
    return motions_[activeMotionIndex_];
}

// 指定モーションの参照データを取得する。
const MotionData &SkinnedModel::GetMotionData() const {
    static const MotionData emptyMotion{"Motion_0", 2.0f, {}};
    if (motions_.empty()) {
        return emptyMotion;
    }
    if (activeMotionIndex_ < 0 || activeMotionIndex_ >= static_cast<int>(motions_.size())) {
        return motions_.front();
    }
    return motions_[static_cast<size_t>(activeMotionIndex_)];
}

// モーション番号を検証し、再生対象を切り替える。
void SkinnedModel::SetActiveMotionIndex(int index) {
    if (index >= 0 && index < static_cast<int>(motions_.size())) {
        activeMotionIndex_ = index;
    }
}

void SkinnedModel::SetActiveMotionName(const std::string &name) {
    MutableMotionData().name = name.empty() ? "CustomMotion" : name;
}

// 再生時刻とループ設定を反映し、現在のモーションを進める。
void SkinnedModel::PlayAnimation(const std::string &animationName) {
    for (size_t i = 0; i < motions_.size(); ++i) {
        if (motions_[i].name == animationName) {
            activeMotionIndex_ = static_cast<int>(i);
            ApplyMotion(0.0f);
            return;
        }
    }
}

void SkinnedModel::EvaluateAnimation(float time) {
    ApplyMotion(time);
}
