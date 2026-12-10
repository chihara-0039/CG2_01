#include "ParticleMotion.h"
#include "MathConstants.h"
#include "AdventureParticlePath.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace Engine {
namespace {
// 共通の直線移動。単位は既存の1/60秒基準を維持する。
void AdvanceLinear(Particle &p, float deltaTime) {
    p.transform.translate.x += p.velocity.x * deltaTime * SimulationTime::kFramesPerSecond;
    p.transform.translate.y += p.velocity.y * deltaTime * SimulationTime::kFramesPerSecond;
    p.transform.translate.z += p.velocity.z * deltaTime * SimulationTime::kFramesPerSecond;
}
// Linear用の移動・拡縮を、共通の更新契約から実行する。
class LinearMotion final : public ParticleMotion {
  public:
    // 速度から座標を積分する。
    void Update(Particle &p, float deltaTime, const ParticleMotionTuning &tuning) const override {
        AdvanceLinear(p, deltaTime);
    }
};
// Accent用の移動・拡縮を、共通の更新契約から実行する。
class AccentMotion final : public ParticleMotion {
  public:
    // 発生位置と経過時間から演出粒の移動・縮小・回転を求める。
    void Update(Particle &p, float /*deltaTime*/, const ParticleMotionTuning &tuning) const override {

        const float age = p.lifeTime, t = age / p.maxTime;
        p.transform.translate = {p.origin.x + p.velocity.x * age,
                                 p.origin.y + p.velocity.y * age - tuning.accentGravity * age * age,
                                 p.origin.z + p.velocity.z * age};
        const float size = (tuning.accentBaseScale + tuning.accentPulseScale * std::sin(t * Math::kPi)) *
                           (1 - tuning.accentShrink * t);
        p.transform.scale = {p.baseScale.x * size, p.baseScale.y * size, 1};
        p.transform.rotate.z = p.phase + age * tuning.accentSpin;
    }
};
// Dust用の移動・拡縮を、共通の更新契約から実行する。
class DustMotion final : public ParticleMotion {
  public:
    // 減衰する移動と拡大で土煙の広がりを求める。
    void Update(Particle &p, float /*deltaTime*/, const ParticleMotionTuning &tuning) const override {

        const float age = p.lifeTime;
        const float spread = (1.0f - std::exp(-age * tuning.dustDrag)) / tuning.dustDrag;
        p.transform.translate = {p.origin.x + p.velocity.x * spread,
                                 p.origin.y + p.velocity.y * spread + age * tuning.dustRise,
                                 p.origin.z + p.velocity.z * spread};
        const float size = tuning.dustBaseScale + tuning.dustScaleGrowth * age / p.maxTime;
        p.transform.scale = {p.baseScale.x * size, p.baseScale.y * size, 1};
        p.transform.rotate.z = p.phase + age * tuning.dustSpin;
    }
};
// Adventure用の移動・拡縮を、共通の更新契約から実行する。
class AdventureMotion final : public ParticleMotion {
  public:
    // 回収・取消・組立の軌跡とリング・柱の拡縮を求める。
    void Update(Particle &p, float deltaTime, const ParticleMotionTuning &tuning) const override {
        AdvanceLinear(p, deltaTime);

        const float t = std::clamp(p.lifeTime / p.maxTime, 0.0f, 1.0f);
        const bool inward = p.adventure == static_cast<int>(AdventureEffectKind::Collect) ||
                            p.adventure == static_cast<int>(AdventureEffectKind::Undo);
        if (inward && p.type == Particle::Type::Adventure && p.shape != ParticleShape::kBubbleRing) {
            p.transform.translate = p.adventure == static_cast<int>(AdventureEffectKind::Undo)
                                        ? AdventureParticlePath::Undo(p.origin, p.target, t, p.phase)
                                        : AdventureParticlePath::Sample(p.origin, p.target, t, p.phase);
        } else if (p.type == Particle::Type::Adventure && p.shape == ParticleShape::kAssembly) {
            p.transform.translate = AdventureParticlePath::Assemble(p.origin, p.target, t);
        } else if (p.type == Particle::Type::Adventure) {
            const float age = p.lifeTime;
            p.transform.translate = {p.origin.x + p.velocity.x * age * SimulationTime::kFramesPerSecond,
                                     p.origin.y + p.velocity.y * age * SimulationTime::kFramesPerSecond -
                                         tuning.adventureGravity * age * age,
                                     p.origin.z + p.velocity.z * age * SimulationTime::kFramesPerSecond};
        }
        float scale = tuning.adventureBaseScale + tuning.adventurePulseScale * std::sin(t * Math::kPi);
        if (p.type == Particle::Type::Ring) {
            scale = inward ? tuning.inwardRingScale - t : tuning.outwardRingScale + tuning.outwardRingGrowth * t;
        }
        if (p.shape == ParticleShape::kBubbleRing) {
            // 割れたシャボン玉は外へ広がる輪だけを短く残す。
            scale = tuning.bubbleRingScale + t * tuning.bubbleRingGrowth;
        } else if (p.shape == ParticleShape::kAssembly || (inward && p.type == Particle::Type::Adventure)) {
            scale *= 1.0f - tuning.adventureShrink * t;
        }
        p.transform.scale = {p.baseScale.x * scale, p.baseScale.y * scale, p.baseScale.z * scale};
        if (p.type == Particle::Type::Cylinder) {
            const float rise = std::clamp(t / tuning.pillarRiseFraction, 0.0f, 1.0f);
            p.transform.scale.y = p.baseScale.y * (tuning.pillarBaseHeight + rise);
        }
        if (p.type == Particle::Type::Adventure &&
            (p.shape == ParticleShape::kStar || p.shape == ParticleShape::kAssembly)) {
            p.transform.rotate.z = p.phase + p.lifeTime * tuning.adventureSpin;
        }
    }
};
// Firework用の移動・拡縮を、共通の更新契約から実行する。
// 石片は発生点からの放物線と回転で落ちる。フレーム数ではなく経過時間から求める。
class DebrisMotion final : public ParticleMotion {
  public:
    // 重力による落下と回転を、発生からの経過時間だけで計算する。
    void Update(Particle &p, float, const ParticleMotionTuning &tuning) const override {
        const float t = p.lifeTime;
        p.transform.translate = {p.origin.x + p.velocity.x * t,
                                 p.origin.y + p.velocity.y * t - tuning.debrisGravity * t * t,
                                 p.origin.z + p.velocity.z * t};
        p.transform.rotate.z = p.phase + t * (std::sin(p.phase) * tuning.debrisSpinSpread +
                                              (p.phase > Math::kPi ? -tuning.debrisBaseSpin : tuning.debrisBaseSpin));
        const float remaining = 1.f - std::clamp(t / p.maxTime, 0.f, 1.f);
        p.transform.scale = {p.baseScale.x * (tuning.debrisMinimumScale + tuning.debrisRemainingScale * remaining),
                             p.baseScale.y * (tuning.debrisMinimumScale + tuning.debrisRemainingScale * remaining), 1};
    }
};
class FireworkMotion final : public ParticleMotion {
  public:
    // 火花の移動に重力と寿命による縮小を加える。
    void Update(Particle &p, float deltaTime, const ParticleMotionTuning &tuning) const override {
        AdvanceLinear(p, deltaTime);

        // 炸裂後の火花を徐々に落下させ、花火らしい放物線を作る。
        p.velocity.y -= tuning.fireworkGravity * deltaTime * SimulationTime::kFramesPerSecond;
        const float remaining = 1.0f - p.lifeTime / p.maxTime;
        const float scale = tuning.fireworkMinimumSize + tuning.fireworkRemainingSize * remaining;
        p.transform.scale = {scale, scale, 1.0f};
    }
};
}
// 種類と振る舞いの対応だけを選ぶ。各粒の状態はParticle側にあり、実装は共有できる。
const ParticleMotion &SelectParticleMotion(const Particle &p) {
    static const LinearMotion linear;
    static const AccentMotion accent;
    static const DustMotion dust;
    static const AdventureMotion adventure;
    static const FireworkMotion firework;
    static const DebrisMotion debris;
    if (p.adventure != 0) {
        return adventure;
    }
    static const auto table = [] {
        std::array<const ParticleMotion *, static_cast<size_t>(Particle::Type::Debris) + 1> result{};
        result.fill(&linear);
        result[static_cast<size_t>(Particle::Type::Firework)] = &firework;
        result[static_cast<size_t>(Particle::Type::Dust)] = &dust;
        result[static_cast<size_t>(Particle::Type::Accent)] = &accent;
        result[static_cast<size_t>(Particle::Type::Debris)] = &debris;
        return result;
    }();
    const auto index = static_cast<size_t>(p.type);
    return index < table.size() ? *table[index] : linear;
}

} // namespace Engine
