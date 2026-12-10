#pragma once
#include "MyMath.h"
#include "../../../Resources/shaders/hlsl/ParticleShapeIds.hlsli"

namespace Engine {
namespace ParticleShape {
inline constexpr float kCircle = PARTICLE_SHAPE_CIRCLE;
inline constexpr float kStreak = PARTICLE_SHAPE_STREAK;
inline constexpr float kCloud = PARTICLE_SHAPE_CLOUD;
inline constexpr float kStar = PARTICLE_SHAPE_STAR;
inline constexpr float kDust = PARTICLE_SHAPE_DUST;
inline constexpr float kAssembly = PARTICLE_SHAPE_ASSEMBLY;
inline constexpr float kBubbleRing = PARTICLE_SHAPE_BUBBLE_RING;
inline constexpr float kStone = PARTICLE_SHAPE_STONE;
}

enum class AdventureEffectKind {
    Step = 1,
    Jump,
    Land,
    Collect,
    Place,
    Undo,
    Key,
    Star
};

// パーティクル1つのデータ構造
struct Particle {
    enum class Type {
        Fall,
        Splash,
        Ring,
        Cylinder,
        Lightning,
        Firework,
        Adventure,
        Dust,
        Accent,
        StormCloud,
        StormRain,
        StormWind,
        Debris
    };
    Type type = Type::Fall;
    Transform transform; // 位置、回転、スケール
    Vector3 velocity;    // 速度
    Vector4 color;       // 色
    int adventure = 0;
    Vector3 origin{}, target{}, baseScale{};
    bool worldAligned = false;
    bool velocityAligned = false; // 雨筋の向きはカメラの上方向ではなく落下速度で決める。
    float shape = ParticleShape::kCircle;
    float phase = 0;
    float initialAlpha = 1.0f;
    bool ambientCloud = false;
    float lifeTime; // 時間(現在)
    float maxTime;  // (最大)
};

} // namespace Engine
