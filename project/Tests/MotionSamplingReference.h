#pragma once
#include "../Engine/Graphics/3D/MotionSampler.h"

// 最適化前の逐次探索を照合用に固定する。実行用コードからは参照しない。
inline float ClampRate(float value) {
    return std::clamp(value, 0.0f, 1.0f);
}

// 旧実装と同じ端点・補間規則で、指定時刻の姿勢を求める。
inline Engine::JointKeyframe ReferenceJointSample(const Engine::JointAnimation &animation,
                                                  const Engine::JointKeyframe &restPose, float loopedTime) {
    if (animation.keyframes.empty()) {
        return restPose;
    }
    if (animation.keyframes.size() == 1) {
        return animation.keyframes.front();
    }
    if (loopedTime <= animation.keyframes.front().time) {
        return animation.keyframes.front();
    }
    if (loopedTime >= animation.keyframes.back().time) {
        return animation.keyframes.back();
    }

    for (size_t keyIndex = 0; keyIndex + 1 < animation.keyframes.size(); ++keyIndex) {
        const auto &keyA = animation.keyframes[keyIndex];
        const auto &keyB = animation.keyframes[keyIndex + 1];
        if (loopedTime < keyA.time || loopedTime > keyB.time) {
            continue;
        }

        float range = keyB.time - keyA.time;
        float rate = range > 0.0f ? ClampRate((loopedTime - keyA.time) / range) : 0.0f;

        Engine::JointKeyframe pose;
        pose.time = loopedTime;
        pose.translation = Engine::MotionSampling::Lerp(keyA.translation, keyB.translation, rate);
        pose.scale = Engine::MotionSampling::Lerp(keyA.scale, keyB.scale, rate);
        if (keyA.isQuaternion && keyB.isQuaternion) {
            pose.rotationQuat = Engine::Math::Slerp(keyA.rotationQuat, keyB.rotationQuat, rate);
            pose.rotation = Engine::Math::ToEuler(pose.rotationQuat);
            pose.isQuaternion = true;
        } else {
            pose.rotation = Engine::MotionSampling::Lerp(keyA.rotation, keyB.rotation, rate);
            pose.rotationQuat = Engine::Math::MakeQuaternionFromEuler(pose.rotation);
            pose.isQuaternion = false;
        }
        return pose;
    }

    return animation.keyframes.back();
}
