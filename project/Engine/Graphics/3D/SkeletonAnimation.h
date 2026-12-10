#pragma once
#include "MyMath.h"
#include <string>
#include <vector>

namespace Engine {
// ボーン (ジョイント) 構造体
struct Joint {
    std::string name;
    Vector3 translation;                                // 親からの相対位置 (初期位置)
    Vector3 rotation;                                   // 回転 (オイラー角 ラジアン)
    Vector3 scale;                                      // スケール
    Quaternion rotationQuat = {0.0f, 0.0f, 0.0f, 1.0f}; // クォータニオン回転
    bool isQuaternion = false;                          // クォータニオンでの更新を行うか

    Vector3 restTranslation = {0.0f, 0.0f, 0.0f};
    Vector3 restRotation = {0.0f, 0.0f, 0.0f};
    Vector3 restScale = {1.0f, 1.0f, 1.0f};
    Quaternion restRotationQuat = {0.0f, 0.0f, 0.0f, 1.0f};
    bool restIsQuaternion = false;

    Matrix4x4 localMatrix;
    Matrix4x4 globalMatrix;
    Matrix4x4 offsetMatrix;         // Bind Poseのグローバル行列の逆行列
    Matrix4x4 externalParentMatrix; // skin外の親Node変換

    int parentIndex = -1;
    std::vector<int> childIndices;
};

// キーフレームアニメーション用構造体
struct JointKeyframe {
    float time = 0.0f; // タイムスタンプ (秒)
    Vector3 translation = {0.0f, 0.0f, 0.0f};
    Vector3 rotation = {0.0f, 0.0f, 0.0f}; // オイラー角 (ラジアン)
    Vector3 scale = {1.0f, 1.0f, 1.0f};
    Quaternion rotationQuat = {0.0f, 0.0f, 0.0f, 1.0f}; // クォータニオン回転
    bool isQuaternion = false;                          // クォータニオンでの補間を行うか
};

struct JointAnimation {
    std::string name;
    std::vector<JointKeyframe> keyframes;
};

struct MotionData {
    std::string name;      // アニメーション名 (glTFから読み込む)
    float duration = 2.0f; // アニメーションの総時間 (秒)
    std::vector<JointAnimation> jointAnimations;
};

} // namespace Engine
