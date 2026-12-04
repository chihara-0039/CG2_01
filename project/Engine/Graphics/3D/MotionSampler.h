#pragma once
#include "SkeletonAnimation.h"
#include <algorithm>
#include <cmath>

// GPU資源から独立した姿勢計算。通常再生とブレンド再生で同じ補間規則を使う。
namespace MotionSampling {
inline Vector3 Lerp(const Vector3 &a, const Vector3 &b, float rate) {
    return {a.x + (b.x - a.x) * rate, a.y + (b.y - a.y) * rate, a.z + (b.z - a.z) * rate};
}

// 逆再生も同じ周期へ収め、不正な時間・長さは先頭の姿勢へ戻す。
inline float LoopTime(float time, float duration) {
    if (!std::isfinite(time)) {
        return 0;
    }
    const float length = std::isfinite(duration) && duration > 0 ? duration : 0.001f;
    const float wrapped = std::fmod(time, length);
    return wrapped < 0 ? wrapped + length : wrapped;
}

// 関節に保存された基準姿勢を、補間用の値として取り出す。
inline JointKeyframe RestPose(const Joint &joint) {
    JointKeyframe pose;
    pose.translation = joint.restTranslation;
    pose.rotation = joint.restRotation;
    pose.scale = joint.restScale;
    pose.rotationQuat = joint.restRotationQuat;
    pose.isQuaternion = joint.restIsQuaternion;
    return pose;
}

// キーは読込・編集時に時刻順へ整列済み。区間は二分探索し、端点はそのまま返す。
inline JointKeyframe Sample(const JointAnimation &animation, const JointKeyframe &rest, float time) {
    const auto &keys = animation.keyframes;
    if (!std::isfinite(time)) {
        return rest;
    }
    if (keys.empty()) {
        return rest;
    }
    if (keys.size() == 1 || time <= keys.front().time) {
        return keys.front();
    }
    if (time >= keys.back().time) {
        return keys.back();
    }
    const auto next = std::lower_bound(keys.begin(), keys.end(), time,
                                       [](const JointKeyframe &key, float value) { return key.time < value; });
    const auto &b = *next;
    const auto &a = *(next - 1);
    const float range = b.time - a.time;
    const float rate = range > 0 ? std::clamp((time - a.time) / range, 0.0f, 1.0f) : 0;
    JointKeyframe pose;
    pose.time = time;
    pose.translation = Lerp(a.translation, b.translation, rate);
    pose.scale = Lerp(a.scale, b.scale, rate);
    if (a.isQuaternion && b.isQuaternion) {
        pose.rotationQuat = Math::Slerp(a.rotationQuat, b.rotationQuat, rate);
        pose.rotation = Math::ToEuler(pose.rotationQuat);
        pose.isQuaternion = true;
    } else {
        pose.rotation = Lerp(a.rotation, b.rotation, rate);
        pose.rotationQuat = Math::MakeQuaternionFromEuler(pose.rotation);
        pose.isQuaternion = false;
    }
    return pose;
}

// トラックが存在しない関節は、現在の表示姿勢ではなく基準姿勢から補う。
inline JointKeyframe SampleJoint(const MotionData &motion, const Joint &joint, size_t index, float time) {
    const JointKeyframe rest = RestPose(joint);
    return index < motion.jointAnimations.size() ? Sample(motion.jointAnimations[index], rest, time) : rest;
}
}
