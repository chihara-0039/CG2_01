#include "ParticleManager.h"
#include "MathConstants.h"
#include "IParticleCollisionWorld.h"
#include "ParticleAppearanceCatalog.h"
#include "LightningDirectionCatalog.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

namespace Engine {
// 雨が地面へ当たる位置に、水しぶきの粒子を発生させる。
void ParticleManager::EmitStormRainSplash(const Vector3 &pos, const Vector4 &color) {
    const int kDropCount = static_cast<int>(emission_.rainDropCount);
    std::uniform_real_distribution<float> angleDistribution(0.0f, Math::kTwoPi);
    std::uniform_real_distribution<float> speedDistribution(0.010f, 0.024f);
    std::uniform_real_distribution<float> lifeDistribution(0.10f, 0.20f);

    for (int i = 0; i < kDropCount && Particles().size() < kMaxParticles; ++i) {
        const float angle = angleDistribution(random_);
        const float speed = speedDistribution(random_);
        Particle splash;
        splash.type = Particle::Type::Splash;
        splash.transform.translate = pos;
        splash.transform.scale = {emission_.rainSplashWidth, emission_.rainSplashHeight, 1.0f};
        splash.transform.rotate = {0.0f, 0.0f, -angle};
        splash.velocity = {std::cos(angle) * speed, emission_.rainSplashRise + speed * emission_.rainSplashSpeedLift,
                           std::sin(angle) * speed};
        splash.color = {color.x * emission_.rainSplashColorGain, color.y * emission_.rainSplashColorGain,
                        color.z * emission_.rainSplashColorGain, (std::max)(color.w, emission_.rainSplashMinimumAlpha)};
        splash.initialAlpha = splash.color.w;
        splash.lifeTime = 0.0f;
        splash.maxTime = lifeDistribution(random_);
        Particles().push_back(splash);
    }
}

// 雪の接触位置へ小さな粒子を出し、地面への着地を表現する。
void ParticleManager::EmitSnowImpact(const Vector3 &pos, const Vector4 &color) {
    std::uniform_real_distribution<float> angleDistribution(0.0f, Math::kTwoPi);
    std::uniform_real_distribution<float> offsetDistribution(-0.07f, 0.07f);
    std::uniform_real_distribution<float> lifeDistribution(0.28f, 0.52f);

    // 着地した雪がふわっと広がる薄い雪煙。
    if (Particles().size() < kMaxParticles) {
        Particle puff;
        puff.type = Particle::Type::Splash;
        puff.transform.translate = {pos.x, pos.y + emission_.snowPuffLift, pos.z};
        puff.transform.scale = {emission_.snowPuffWidth, emission_.snowPuffHeight, 1.0f};
        puff.transform.rotate = {0.0f, 0.0f, angleDistribution(random_)};
        puff.velocity = {0.0f, 0.0f, 0.0f};
        puff.color = {color.x, color.y, color.z, emission_.snowPuffAlpha};
        puff.initialAlpha = puff.color.w;
        puff.lifeTime = 0.0f;
        puff.maxTime = emission_.snowPuffLife;
        Particles().push_back(puff);
    }

    // 数枚だけ跳ね、すぐに速度を失う小さな雪片。
    const int kFlakeCount = static_cast<int>(emission_.snowFlakeCount);
    for (int i = 0; i < kFlakeCount && Particles().size() < kMaxParticles; ++i) {
        const float angle = angleDistribution(random_);
        Particle flake;
        flake.type = Particle::Type::Splash;
        flake.transform.translate = {pos.x + offsetDistribution(random_), pos.y + emission_.snowFlakeLift,
                                     pos.z + offsetDistribution(random_)};
        flake.transform.scale = {emission_.snowFlakeSize, emission_.snowFlakeSize, 1.0f};
        flake.transform.rotate = {0.0f, 0.0f, angle};
        flake.velocity = {std::cos(angle) * emission_.snowFlakeSpeed, emission_.snowFlakeSpeed,
                          std::sin(angle) * emission_.snowFlakeSpeed};
        flake.color = {color.x, color.y, color.z, (std::max)(color.w, emission_.snowFlakeMinimumAlpha)};
        flake.initialAlpha = flake.color.w;
        flake.lifeTime = 0.0f;
        flake.maxTime = lifeDistribution(random_);
        Particles().push_back(flake);
    }
}

// 指定位置からしぶきの粒子を広げる。
void ParticleManager::EmitSplash(const Vector3 &pos, const Vector4 &color) {
    constexpr int kSplashCount = 8;
    constexpr float kPi = Math::kPi;

    std::uniform_real_distribution<float> distRotate(-kPi, kPi);
    std::uniform_real_distribution<float> distScale(0.4f, 1.5f);
    std::uniform_real_distribution<float> distOffset(-0.08f, 0.08f);
    std::uniform_real_distribution<float> distLife(0.18f, 0.28f);
    std::uniform_real_distribution<float> distSplashSpeed(0.018f, 0.060f);
    std::uniform_real_distribution<float> distUnit(-1.0f, 1.0f);

    if (Particles().size() < kMaxParticles) {
        Particle cylinder;
        cylinder.type = Particle::Type::Cylinder;
        cylinder.transform.translate = {pos.x, pos.y - 0.05f, pos.z};
        cylinder.transform.scale = {0.7f, 0.8f, 0.7f};
        cylinder.transform.rotate = {0.0f, distRotate(random_), 0.0f};
        cylinder.velocity = {0.0f, 0.0f, 0.0f};
        cylinder.color = {color.x * 0.55f, color.y * 0.75f, 1.0f, 0.28f};
        cylinder.initialAlpha = cylinder.color.w;
        cylinder.lifeTime = 0.0f;
        cylinder.maxTime = 0.45f;
        Particles().push_back(cylinder);
    }

    if (Particles().size() < kMaxParticles) {
        Particle ring;
        ring.type = Particle::Type::Ring;
        ring.transform.translate = {pos.x, pos.y + 0.22f, pos.z};
        ring.transform.scale = {0.25f, 0.25f, 1.0f};
        ring.transform.rotate = {0.0f, 0.0f, distRotate(random_)};
        ring.velocity = {0.0f, 0.0f, 0.0f};
        ring.color = {color.x, color.y, color.z, 0.75f};
        ring.initialAlpha = ring.color.w;
        ring.lifeTime = 0.0f;
        ring.maxTime = 0.35f;
        Particles().push_back(ring);
    }

    for (int i = 0; i < kSplashCount; ++i) {
        if (Particles().size() >= kMaxParticles) {
            break;
        }

        const float speed = distSplashSpeed(random_);
        Vector3 direction = {};
        float lengthSquared = 0.0f;
        do {
            direction = {distUnit(random_), distUnit(random_), distUnit(random_)};
            lengthSquared = direction.x * direction.x + direction.y * direction.y + direction.z * direction.z;
        } while (lengthSquared < 0.0001f || lengthSquared > 1.0f);
        const float inverseLength = 1.0f / std::sqrt(lengthSquared);
        direction.x *= inverseLength;
        direction.y *= inverseLength;
        direction.z *= inverseLength;
        Particle p;
        p.type = Particle::Type::Splash;
        p.transform.translate = {pos.x + distOffset(random_), pos.y + 0.2f + distOffset(random_),
                                 pos.z + distOffset(random_)};
        p.transform.scale = {0.05f, distScale(random_), 1.0f};
        p.transform.rotate = {distRotate(random_), distRotate(random_), distRotate(random_)};

        p.velocity = {direction.x * speed, direction.y * speed, direction.z * speed};
        p.color = color;
        p.initialAlpha = p.color.w;
        p.lifeTime = 0.0f;
        p.maxTime = distLife(random_);

        Particles().push_back(p);
    }
}

// 中心から放射状に粒子を飛ばし、花火の広がりを作る。
void ParticleManager::EmitFireworkBurst(const Vector3 &pos) {
    constexpr float kPi = Math::kPi;
    std::uniform_real_distribution<float> zeroOne(0.0f, 1.0f);
    std::uniform_real_distribution<float> angle(0.0f, kPi * 2.0f);
    std::uniform_real_distribution<float> speed(0.055f, 0.115f);
    std::uniform_real_distribution<float> life(1.15f, 1.85f);
    std::uniform_real_distribution<float> offset(-0.08f, 0.08f);
    // 花火一輪ごとの大きさと密度を変え、同じ形が並ばないようにする。
    const float burstScale = emission_.fireworkScale + zeroOne(random_) * emission_.fireworkScaleSpread;
    const int sparkCount =
        static_cast<int>(emission_.fireworkCount) + static_cast<int>(zeroOne(random_) * emission_.fireworkCountSpread);

    const int pattern = static_cast<int>(zeroOne(random_) * 3) % 3;
    const int palette = static_cast<int>(zeroOne(random_) * 4.0f) % 4;
    const auto &colors = appearance_.fireworks[palette];
    const Vector4 primary = colors.primary;
    const Vector4 secondary = colors.secondary;

    // 横方向を広くした球状に火花を飛ばし、大輪でも粒がまばらにならない密度を保つ。
    for (int i = 0; i < sparkCount && Particles().size() < kMaxParticles; ++i) {
        const float azimuth = angle(random_);
        const float y = zeroOne(random_) * 2.0f - 1.0f;
        const float horizontal = std::sqrt((std::max)(0.0f, 1.0f - y * y));
        const float sparkSpeed = speed(random_) * burstScale;

        Particle spark;
        spark.type = Particle::Type::Firework;
        spark.shape = i % 4 == 0 ? ParticleShape::kStar : ParticleShape::kCircle;
        spark.transform.translate = {pos.x + offset(random_), pos.y + offset(random_), pos.z + offset(random_)};
        spark.transform.scale = {emission_.fireworkSparkSize * burstScale, emission_.fireworkSparkSize * burstScale,
                                 1.0f};
        spark.transform.rotate = {0.0f, 0.0f, azimuth};
        spark.velocity = {std::cos(azimuth) * horizontal * sparkSpeed * emission_.fireworkHorizontalSpread,
                          y * sparkSpeed,
                          std::sin(azimuth) * horizontal * sparkSpeed * emission_.fireworkHorizontalSpread};
        if (pattern != 0) {
            const float lobe = pattern == 2 ? .68f + .32f * std::cos(azimuth * 5) : 1.0f;
            spark.velocity = {std::cos(azimuth) * sparkSpeed * lobe * emission_.fireworkHorizontalSpread,
                              std::sin(azimuth) * sparkSpeed * lobe, (zeroOne(random_) - .5f) * .012f};
        }
        spark.color = (i % 4 == 0) ? secondary : primary;
        spark.initialAlpha = 1.0f;
        spark.lifeTime = 0.0f;
        spark.maxTime = life(random_);
        Particles().push_back(spark);
    }

    // 炸裂中心の閃光と広がる輪で「開く」瞬間を強調する。
    if (Particles().size() < kMaxParticles) {
        Particle flash;
        flash.type = Particle::Type::Ring;
        flash.transform.translate = pos;
        flash.transform.scale = {emission_.fireworkFlashSize * burstScale, emission_.fireworkFlashSize * burstScale,
                                 1.0f};
        flash.transform.rotate = {};
        flash.velocity = {};
        flash.color = secondary;
        flash.initialAlpha = emission_.fireworkFlashAlpha;
        flash.lifeTime = 0.0f;
        flash.maxTime = emission_.fireworkFlashLife;
        Particles().push_back(flash);
    }
}

void ParticleManager::EmitHitEffect(const Vector3 &pos) {
    EmitHitEffect(pos, HitEffectSettings{});
}

// プリセットに従って、衝撃の光や破片を発生させる。
void ParticleManager::EmitHitEffect(const Vector3 &pos, const HitEffectSettings &settings) {
    constexpr float kPi = Math::kPi;
    std::uniform_real_distribution<float> distAngle(-0.18f, 0.18f);
    std::uniform_real_distribution<float> distOffset(-0.12f, 0.12f);
    std::uniform_real_distribution<float> distSparkLife(0.13f, 0.28f);
    std::uniform_real_distribution<float> distSparkSpeed(0.035f * settings.sparkSpeed, 0.105f * settings.sparkSpeed);
    std::uniform_real_distribution<float> distSparkTone(0.0f, 1.0f);
    std::uniform_real_distribution<float> distDirection(-1.0f, 1.0f);
    const float size = settings.size < 0.1f ? 0.1f : settings.size;
    const float brightness = settings.brightness < 0.0f ? 0.0f : settings.brightness;
    const float lifeScale = settings.lifeScale < 0.05f ? 0.05f : settings.lifeScale;
    const float alphaScale = brightness < 1.0f ? brightness : 1.0f;
    const float sparkLength = settings.sparkLength < 0.1f ? 0.1f : settings.sparkLength;
    const float scatterRadius = settings.scatterRadius < 0.0f ? 0.0f : settings.scatterRadius;
    const float corePower = settings.corePower < 0.0f ? 0.0f : settings.corePower;
    const float crossPower = settings.crossPower < 0.0f ? 0.0f : settings.crossPower;
    const float pillarPower = settings.pillarPower < 0.0f ? 0.0f : settings.pillarPower;
    const float lightningLength = settings.lightningLength < 0.1f ? 0.1f : settings.lightningLength;
    const float lightningSpread = settings.lightningSpread < 0.0f ? 0.0f : settings.lightningSpread;
    const float lightningPower = settings.lightningPower < 0.0f ? 0.0f : settings.lightningPower;

    auto tintColor = [&](const Vector4 &color, float r, float g, float b, float a) {
        return Vector4{color.x * r * brightness, color.y * g * brightness, color.z * b * brightness,
                       color.w * a * alphaScale};
    };

    auto pushParticle = [&](const Particle &particle) {
        if (Particles().size() < kMaxParticles) {
            Particles().push_back(particle);
        }
    };

    auto pushPlane = [&](const Vector3 &translate, const Vector3 &scale, float rotateZ, const Vector4 &color,
                         float lifeTime, const Vector3 &velocity = {0.0f, 0.0f, 0.0f},
                         Particle::Type type = Particle::Type::Splash) {
        Particle particle;
        particle.type = type;
        particle.transform.translate = translate;
        particle.transform.scale = scale;
        particle.transform.rotate = {0.0f, 0.0f, rotateZ};
        particle.velocity = velocity;
        particle.color = color;
        particle.initialAlpha = color.w;
        particle.lifeTime = 0.0f;
        particle.maxTime = lifeTime;
        pushParticle(particle);
    };

    // 斬撃が当たった瞬間の白い芯
    Particle core;
    core.type = Particle::Type::Splash;
    core.transform.translate = pos;
    core.transform.scale = {1.15f * size * corePower, 1.15f * size * corePower, 1.0f};
    core.transform.rotate = {0.0f, 0.0f, 0.0f};
    core.velocity = {0.0f, 0.0f, 0.0f};
    core.color = tintColor(settings.coreColor, 1.35f, 1.25f, 1.15f, 1.0f);
    core.initialAlpha = core.color.w;
    core.lifeTime = 0.0f;
    core.maxTime = 0.13f * lifeScale;
    if (corePower > 0.01f) {
        pushParticle(core);
    }

    // ビームサーベルの軌跡。少しずつ角度と位置をずらして厚みを出す。
    int slashCount = std::clamp(settings.slashCount, 1, 32);
    for (int i = 0; i < slashCount; ++i) {
        float t = slashCount <= 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(slashCount - 1);
        float angle = settings.slashAngle - settings.slashSpread * 0.5f + t * settings.slashSpread;
        if (settings.randomizeDirection) {
            angle += distAngle(random_) * 0.35f;
        }
        float side = t - 0.5f;
        const float positionJitter = settings.randomizePosition ? distOffset(random_) * size * 0.35f : 0.0f;
        const float scaleJitter = settings.randomizeScale ? 0.88f + distSparkTone(random_) * 0.24f : 1.0f;
        const float lifeJitter = settings.randomizeLifetime ? 0.85f + distSparkTone(random_) * 0.30f : 1.0f;
        Vector3 slashPos = {pos.x + side * 0.30f * size + positionJitter,
                            pos.y + (0.05f + std::sin(t * kPi) * 0.12f) * size + positionJitter,
                            pos.z + side * 0.10f * size + positionJitter};
        Vector4 slashColor = (!settings.randomizeColor || i % 2 == 0)
                                 ? tintColor(settings.slashColor, 1.0f, 1.0f, 1.0f, 0.82f)
                                 : tintColor(settings.slashColor, 0.58f, 0.80f, 1.0f, 0.62f);
        pushPlane(slashPos,
                  {(0.11f + 0.04f * std::sin(t * kPi)) * size * scaleJitter,
                   (2.85f - 0.45f * std::abs(side)) * size * scaleJitter, 1.0f},
                  angle, slashColor, (0.18f + 0.04f * t) * lifeScale * lifeJitter);
    }

    int lightningCount = std::clamp(settings.lightningCount, 0, 12);
    if (lightningCount > 0 && lightningPower > 0.01f) {
        std::uniform_real_distribution<float> distLightningAngle(-kPi, kPi);
        std::uniform_real_distribution<float> distLightningRadius(0.0f, 1.0f);
        std::uniform_real_distribution<float> distLightningLife(0.07f, 0.16f);

        const int lightningSegments = std::clamp(settings.lightningSegments, 2, 16);
        for (int i = 0; i < lightningCount; ++i) {
            const auto &direction = LightningDirections::Get(settings.lightningMode);
            float angle = LightningDirections::DirectedAngle(direction, settings.slashAngle,
                                                             settings.lightningDirection, i);
            if (direction.radial) {
                // 放射モードだけ乱数を消費し、他のモードの粒子の並びを変えない。
                angle = settings.randomizeDirection
                            ? distLightningAngle(random_)
                            : (static_cast<float>(i) / static_cast<float>(lightningCount)) * kPi * 2.0f;
            }
            if (settings.lightningMode != 0 && settings.randomizeDirection) {
                angle += distDirection(random_) * settings.lightningDirectionSpread;
            }
            const float distance =
                settings.randomizePosition ? distLightningRadius(random_) * 0.12f * size * lightningSpread : 0.0f;
            Vector3 boltCursor = {pos.x + std::cos(angle) * distance,
                                  pos.y + (settings.randomizePosition ? distOffset(random_) * size : 0.0f),
                                  pos.z + (settings.randomizePosition ? distOffset(random_) * size * 0.35f : 0.0f)};
            std::vector<Vector3> mainBoltPoints;
            std::vector<float> mainBoltAngles;
            mainBoltPoints.reserve(static_cast<size_t>(lightningSegments) + 1);
            mainBoltAngles.reserve(lightningSegments);
            mainBoltPoints.push_back(boltCursor);
            const float boltTone = settings.randomizeColor ? distSparkTone(random_) : 0.35f;
            const float boltWidth = (0.018f + 0.016f * boltTone) * size * lightningPower * settings.lightningWidth;
            const float boltLife = (settings.randomizeLifetime ? distLightningLife(random_) : 0.115f) * lifeScale;
            const float colorVariation = settings.randomizeColor ? 0.82f + boltTone * 0.36f : 1.0f;
            const Vector4 boltColor = tintColor(settings.lightningColor, 1.45f * colorVariation, 1.35f * colorVariation,
                                                1.20f * colorVariation, 0.68f * lightningPower);
            const Vector4 glowColor = tintColor(settings.lightningGlowColor, 1.0f, 1.0f, 1.0f,
                                                settings.lightningGlowOpacity * lightningPower);

            for (int segment = 0; segment < lightningSegments; ++segment) {
                const float segmentScale = settings.randomizeScale ? 0.72f + distSparkTone(random_) * 0.56f : 1.0f;
                const float segmentLength =
                    size * lightningLength * segmentScale / static_cast<float>(lightningSegments);
                const float jitter = settings.randomizeDirection ? distAngle(random_) * (1.8f + lightningSpread) : 0.0f;
                angle += jitter;

                const Vector3 direction = {std::cos(angle), std::sin(angle), 0.0f};
                const Vector3 segmentCenter = {boltCursor.x + direction.x * segmentLength * 0.5f,
                                               boltCursor.y + direction.y * segmentLength * 0.5f, boltCursor.z};
                if (settings.lightningGlowOpacity > 0.001f) {
                    pushPlane(segmentCenter, {boltWidth * settings.lightningGlowWidth, segmentLength * 1.34f, 1.0f},
                              angle - kPi * 0.5f, glowColor, boltLife * 1.15f, {0.0f, 0.0f, 0.0f},
                              Particle::Type::Lightning);
                }
                pushPlane(segmentCenter, {boltWidth, segmentLength * 1.30f, 1.0f}, angle - kPi * 0.5f, boltColor,
                          boltLife, {0.0f, 0.0f, 0.0f}, Particle::Type::Lightning);

                boltCursor.x += direction.x * segmentLength;
                boltCursor.y += direction.y * segmentLength;
                mainBoltPoints.push_back(boltCursor);
                mainBoltAngles.push_back(angle);
            }

            const int branchCount = std::clamp(settings.lightningBranchCount, 0, 12);
            const int branchSegments = std::clamp(lightningSegments / 2, 2, 4);
            for (int branch = 0; branch < branchCount; ++branch) {
                const int pointIndex = 1 + (branch * (lightningSegments - 1)) / (branchCount > 0 ? branchCount : 1);
                Vector3 branchCursor = mainBoltPoints[pointIndex];
                const float branchSide = branch % 2 == 0 ? 1.0f : -1.0f;
                float branchAngle =
                    mainBoltAngles[pointIndex - 1] +
                    branchSide * (0.35f + settings.lightningBranchSpread * (0.45f + 0.35f * distSparkTone(random_)));
                const float branchTotalLength =
                    size * lightningLength * settings.lightningBranchLength * (0.72f + 0.38f * distSparkTone(random_));
                const float branchWidth =
                    0.022f * size * lightningPower * settings.lightningWidth * settings.lightningBranchWidth;
                const float branchLife =
                    (settings.randomizeLifetime ? distLightningLife(random_) : 0.10f) * lifeScale * 0.9f;
                const Vector4 branchColor =
                    tintColor(settings.lightningColor, 1.15f, 1.25f, 1.25f, 0.48f * lightningPower);
                const Vector4 branchGlowColor = tintColor(settings.lightningGlowColor, 1.0f, 1.0f, 1.0f,
                                                          settings.lightningGlowOpacity * lightningPower * 0.65f);

                for (int segment = 0; segment < branchSegments; ++segment) {
                    if (settings.randomizeDirection) {
                        branchAngle += distAngle(random_) * (1.2f + settings.lightningBranchSpread);
                    }
                    const float segmentLength = branchTotalLength / static_cast<float>(branchSegments);
                    const Vector3 direction = {std::cos(branchAngle), std::sin(branchAngle), 0.0f};
                    const Vector3 segmentCenter = {branchCursor.x + direction.x * segmentLength * 0.5f,
                                                   branchCursor.y + direction.y * segmentLength * 0.5f, branchCursor.z};
                    if (settings.lightningGlowOpacity > 0.001f) {
                        pushPlane(segmentCenter,
                                  {branchWidth * settings.lightningGlowWidth, segmentLength * 1.34f, 1.0f},
                                  branchAngle - kPi * 0.5f, branchGlowColor, branchLife * 1.15f, {0.0f, 0.0f, 0.0f},
                                  Particle::Type::Lightning);
                    }
                    pushPlane(segmentCenter, {branchWidth, segmentLength * 1.30f, 1.0f}, branchAngle - kPi * 0.5f,
                              branchColor, branchLife, {0.0f, 0.0f, 0.0f}, Particle::Type::Lightning);
                    branchCursor.x += direction.x * segmentLength;
                    branchCursor.y += direction.y * segmentLength;
                }
            }
        }
    }

    // 交差する鋭い閃光。画面で一目わかる派手さ用。
    if (crossPower > 0.01f) {
        pushPlane({pos.x, pos.y + 0.02f * size, pos.z}, {0.055f * size, 3.45f * size * crossPower, 1.0f},
                  settings.slashAngle - 0.72f, tintColor(settings.crossColor, 1.35f, 1.2f, 1.0f, 0.95f),
                  0.16f * lifeScale);
        pushPlane({pos.x, pos.y + 0.02f * size, pos.z}, {0.050f * size, 2.55f * size * crossPower, 1.0f},
                  settings.slashAngle + 0.78f, tintColor(settings.crossColor, 0.76f, 0.96f, 1.0f, 0.70f),
                  0.14f * lifeScale);
        pushPlane({pos.x, pos.y + 0.03f * size, pos.z}, {0.30f * size, 1.55f * size * crossPower, 1.0f},
                  settings.slashAngle + 0.04f, tintColor(settings.crossColor, 1.15f, 1.05f, 1.0f, 0.52f),
                  0.20f * lifeScale);
    }

    for (int ringIndex = 0; ringIndex < 3; ++ringIndex) {
        Particle ring;
        ring.type = Particle::Type::Ring;
        ring.transform.translate = {pos.x, pos.y + 0.04f * ringIndex, pos.z};
        ring.transform.scale = {0.18f * size * settings.ringPower, 0.18f * size * settings.ringPower, 1.0f};
        ring.transform.rotate = {0.0f, 0.0f, -0.35f + ringIndex * 0.38f};
        ring.velocity = {0.0f, 0.0f, 0.0f};
        ring.color = ringIndex == 0   ? tintColor(settings.ringColor, 1.4f, 1.25f, 1.1f, 0.72f)
                     : ringIndex == 1 ? tintColor(settings.ringColor, 0.65f, 0.90f, 1.0f, 0.55f)
                                      : tintColor(settings.ringColor, 1.0f, 1.0f, 1.0f, 0.42f);
        ring.initialAlpha = ring.color.w;
        ring.lifeTime = 0.0f;
        ring.maxTime = (0.20f + 0.08f * ringIndex) * lifeScale;
        pushParticle(ring);
    }

    Particle pillar;
    pillar.type = Particle::Type::Cylinder;
    pillar.transform.translate = {pos.x, pos.y - 0.16f * size, pos.z};
    pillar.transform.scale = {0.42f * size, 1.0f * size * pillarPower, 0.42f * size};
    pillar.transform.rotate = {0.0f, 0.0f, 0.0f};
    pillar.velocity = {0.0f, 0.0f, 0.0f};
    pillar.color = tintColor(settings.pillarColor, 0.45f, 0.85f, 1.0f, 0.34f * pillarPower);
    pillar.initialAlpha = pillar.color.w;
    pillar.lifeTime = 0.0f;
    pillar.maxTime = 0.22f * lifeScale;
    if (pillarPower > 0.01f) {
        pushParticle(pillar);
    }

    int sparkCount = std::clamp(settings.sparkCount, 0, 160);
    for (int i = 0; i < sparkCount; ++i) {
        float baseAngle = (static_cast<float>(i) / static_cast<float>(sparkCount)) * kPi * 2.0f;
        float angle = baseAngle + (settings.randomizeDirection ? distAngle(random_) : 0.0f);
        float tone = settings.randomizeColor || settings.randomizeScale ? distSparkTone(random_) : 0.5f;
        float speed = settings.randomizeScale ? distSparkSpeed(random_) : 0.07f * settings.sparkSpeed;
        const float offsetX = settings.randomizePosition ? distOffset(random_) * size * scatterRadius : 0.0f;
        const float offsetY = settings.randomizePosition ? distOffset(random_) * size * scatterRadius : 0.0f;
        const float offsetZ = settings.randomizePosition ? distOffset(random_) * size * scatterRadius : 0.0f;
        Vector3 sparkPos = {pos.x + offsetX, pos.y + offsetY, pos.z + offsetZ};
        Vector3 sparkVelocity = {std::cos(angle) * speed, std::sin(angle) * speed * 0.35f,
                                 std::sin(angle * 1.7f) * speed};
        Vector4 sparkColor = (!settings.randomizeColor || tone < settings.blueRatio)
                                 ? tintColor(settings.sparkColor, 1.05f, 1.0f, 1.0f, 0.88f)
                                 : tintColor(settings.sparkSecondaryColor, 1.0f, 1.0f, 1.0f, 0.88f);
        const float sparkLife = (settings.randomizeLifetime ? distSparkLife(random_) : 0.205f) * lifeScale;
        pushPlane(sparkPos, {(0.025f + 0.02f * tone) * size, (0.62f + 0.72f * tone) * size * sparkLength, 1.0f}, angle,
                  sparkColor, sparkLife, sparkVelocity);
    }
}

// 着地地点へ土煙を発生させ、接地の手応えを伝える。
void ParticleManager::EmitLandingDust(const Vector3 &pos) {
    // 既存の柔らかい雲描画を短い土煙へ流用し、発光スパークは出さない。
    for (int i = 0; i < static_cast<int>(emission_.landingCount) && Particles().size() < kMaxParticles; ++i) {
        const float angle = static_cast<float>(i) * Math::kTwoPi / emission_.landingCount;
        Particle puff{};
        puff.type = Particle::Type::StormCloud;
        puff.transform.translate = {pos.x + std::cos(angle) * emission_.landingRadius, pos.y + emission_.landingHeight,
                                    pos.z + std::sin(angle) * emission_.landingRadius};
        puff.transform.scale = {emission_.landingWidth, emission_.landingThickness, 1};
        puff.transform.rotate = {0, 0, angle};
        puff.velocity = {std::cos(angle) * emission_.landingSpeed, emission_.landingRise,
                         std::sin(angle) * emission_.landingSpeed};
        puff.color = {.82f, .76f, .63f, .32f};
        puff.initialAlpha = puff.color.w;
        puff.maxTime = emission_.landingLife;
        Particles().push_back(puff);
    }
}

// 到着演出の指定位置に、雲の粒子を発生させる。
void ParticleManager::EmitArrivalCloud(const Vector3 &pos, bool bank) {
    // ビルボードを実空間へ置き、カメラの移動に伴う奥行きとモデルとの重なりを作る。
    const int count = bank ? 8 : 2;
    for (int i = 0; i < count && Particles().size() < kMaxParticles; ++i) {
        const float angle = static_cast<float>(i) * Math::kTwoPi / static_cast<float>(count);
        Particle cloud{};
        cloud.type = Particle::Type::StormCloud;
        const float radius = bank ? 4.0f : .75f;
        cloud.transform.translate = {pos.x + std::cos(angle) * radius, pos.y + 1.2f, pos.z + std::sin(angle) * radius};
        const float size = bank ? 2.4f : .5f;
        cloud.transform.scale = {size, size * .65f, 1};
        cloud.transform.rotate = {0, 0, angle};
        cloud.velocity = {std::cos(angle) * .008f, .006f, std::sin(angle) * .008f};
        cloud.color = {.93f, .97f, 1, bank ? .22f : .12f};
        cloud.initialAlpha = cloud.color.w;
        cloud.maxTime = bank ? 1.2f : .4f;
        Particles().push_back(cloud);
    }
}

// 足元の小さな塊を後方へ散らす。寿命と大きさをずらし、規則的な輪に見せない。
void ParticleManager::EmitDust(const Vector3 &position, const Vector3 &motion, float strength) {
    EmitSurfaceContact(position, motion, strength, ContactSurface::Dirt);
}

// 土・石・雪は薄い煙、氷は欠片、雨に濡れた床は小さな飛沫として散らす。
void ParticleManager::EmitSurfaceContact(const Vector3 &position, const Vector3 &motion, float strength,
                                        ContactSurface surface) {
    strength = std::clamp(strength, .35f, 2.0f);
    std::uniform_real_distribution<float> unit(0, 1);
    const float speed = std::hypot(motion.x, motion.z);
    const Vector3 back = speed > .001f ? Vector3{-motion.x / speed, 0, -motion.z / speed} : Vector3{};
    const int count = static_cast<int>(emission_.contactCountBase + strength * emission_.contactCountGain);
    for (int i = 0; i < count && Particles().size() < kMaxParticles; ++i) {
        const float angle = unit(random_) * Math::kTwoPi;
        const float radius = emission_.contactRadiusBase + unit(random_) * emission_.contactRadiusSpread;
        const float size =
            (emission_.contactSizeBase + unit(random_) * emission_.contactSizeSpread) * std::sqrt(strength);
        Particle p{};
        p.type = Particle::Type::Dust;
        p.origin = {position.x + std::cos(angle) * radius,
                    position.y + emission_.contactHeight + unit(random_) * emission_.contactHeightSpread,
                    position.z + std::sin(angle) * radius};
        p.transform.translate = p.origin;
        p.baseScale = {size * (1 + unit(random_) * emission_.contactWidthSpread), size, 1};
        p.transform.scale = p.baseScale;
        p.phase = angle;
        p.velocity = {(std::cos(angle) * emission_.contactRadialSpeed + back.x * emission_.contactBackSpeed) * strength,
                      emission_.contactRiseBase + unit(random_) * emission_.contactRiseSpread,
                      (std::sin(angle) * emission_.contactRadialSpeed + back.z * emission_.contactBackSpeed) *
                          strength};
        const float shade = emission_.contactShadeBase + unit(random_) * emission_.contactShadeSpread;
        const auto &dust = appearance_.ForSurface(surface);
        p.color = {dust.color.x * shade, dust.color.y * shade, dust.color.z * shade, dust.color.w};
        p.velocity.y *= dust.lift;
        p.initialAlpha = p.color.w;
        p.maxTime = emission_.contactLifeBase + unit(random_) * emission_.contactLifeSpread;
        p.shape = ParticleShape::kDust;
        if (dust.chip && i % dust.chip->interval == 0) {
            const auto &chip = *dust.chip;
            p.type = chip.type;
            p.shape = chip.shape;
            const float chipSize = chip.size + unit(random_) * chip.sizeSpread;
            p.baseScale = {chipSize, chipSize * chip.stretch, 1};
            p.transform.scale = p.baseScale;
            p.color = chip.color;
            p.velocity.y = emission_.contactChipRise + unit(random_) * emission_.contactChipRiseSpread;
            p.maxTime = chip.life + unit(random_) * chip.lifeSpread;
            p.initialAlpha = p.color.w;
        }
        Particles().push_back(p);
    }
}

// 打刻は紙面に沿って散らし、風は上向き、目標の光は少量だけ漂わせる。
void ParticleManager::EmitSceneEffect(SceneEffect effect, const Vector3 &position, bool warm) {
    std::uniform_real_distribution<float> unit(0, 1);
    const bool stamp = effect == SceneEffect::Stamp;
    const bool dash = effect == SceneEffect::Dash;
    const bool trail = effect == SceneEffect::FallTrail || dash;
    const bool glow = effect == SceneEffect::Glow;
    const int count = stamp ? 30 : trail ? 4 : glow ? 2 : effect == SceneEffect::Ladder ? 5 : 20;
    for (int i = 0; i < count && Particles().size() < kMaxParticles; ++i) {
        const float angle = unit(random_) * Math::kTwoPi;
        const float radius = glow ? .35f : trail ? .4f : stamp ? 1.15f : .22f;
        Particle p{};
        p.type = Particle::Type::Accent;
        p.origin = {position.x + std::cos(angle) * radius,
                    position.y + (stamp ? std::sin(angle) * radius : unit(random_) * .35f),
                    position.z + (stamp ? -.08f : std::sin(angle) * radius)};
        p.transform.translate = p.origin;
        const float size = glow ? .06f : stamp ? .06f + unit(random_) * .05f : .09f;
        p.baseScale = trail ? Vector3{.018f, .25f + unit(random_) * .3f, 1} : Vector3{size, size, 1};
        p.transform.scale = p.baseScale;
        const float speed = stamp ? 1.2f + unit(random_) : glow ? .12f : .7f;
        p.velocity = {std::cos(angle) * speed,
                      stamp   ? std::sin(angle) * speed
                      : trail ? 2.4f
                      : glow  ? .35f
                              : .6f + unit(random_),
                      stamp ? -.12f : std::sin(angle) * speed};
        p.phase = trail ? 0 : angle;
        p.color = warm || effect == SceneEffect::Retry || effect == SceneEffect::Switch ? Vector4{.95f, .63f, .18f, .5f}
                                                                                        : Vector4{.18f, .70f, 1, .42f};
        if (dash) {
            p.color = {.72f, .91f, 1, .38f};
        }
        if (stamp) {
            // インクは通常合成に回し、金色の星だけを光らせる。
            p.color = i % 3 == 0 ? Vector4{1, .65f, .18f, .55f} : Vector4{.55f, .12f, .10f, .65f};
            p.shape = i % 3 == 0 ? ParticleShape::kStar : ParticleShape::kCircle;
        } else {
            p.shape = trail ? ParticleShape::kStreak : ParticleShape::kStar;
        }
        p.initialAlpha = p.color.w;
        p.lifeTime = stamp ? -(i % 3) * .025f : effect == SceneEffect::Retry ? -.25f : 0;
        p.maxTime = trail                          ? .30f
                    : glow                         ? .75f
                    : effect == SceneEffect::Retry ? .85f
                    : stamp                        ? .85f + unit(random_) * .1f
                                                   : .45f + unit(random_) * .25f;
        Particles().push_back(p);
    }
}

// 一回の出来事に、発生時刻をずらした粒・リング・光柱を重ねて強弱を付ける。
void ParticleManager::EmitAdventureEffect(AdventureEffect effect, const Vector3 &position, const Vector3 &target) {
    const bool moving =
        effect == AdventureEffect::Step || effect == AdventureEffect::Jump || effect == AdventureEffect::Land;
    if (moving) {
        EmitDust(position, {}, effect == AdventureEffect::Step ? .55f : effect == AdventureEffect::Jump ? .85f : 1.5f);
        return;
    }
    const bool inward = effect == AdventureEffect::Collect || effect == AdventureEffect::Undo;
    const bool star = effect == AdventureEffect::Star;
    const bool golden = effect == AdventureEffect::Key || star;
    const Vector4 color = golden                            ? Vector4{.95f, .58f, .10f, .56f}
                          : effect == AdventureEffect::Undo ? Vector4{.68f, .26f, .95f, .60f}
                                                            : Vector4{.10f, .68f, 1.0f, .62f};
    std::uniform_real_distribution<float> unit(0, 1);
    const int count = star ? 48 : inward ? 36 : 28;
    for (int i = 0; i < count && Particles().size() < kMaxParticles; ++i) {
        // 回収は3本の渦、取消は四角いかけら、祝福は大きい星と細い光筋に分ける。
        const float angle =
            inward ? (i % 3) * 2.0943951f + (i / 3) * .07f : i * Math::kTwoPi / count + unit(random_) * .2f;
        const float radius = star ? .55f + unit(random_) * .35f : .55f;
        Particle p{};
        p.type = Particle::Type::Adventure;
        p.adventure = static_cast<int>(effect);
        p.phase = angle;
        p.origin = {position.x + std::cos(angle) * radius, position.y + .08f + unit(random_) * (star ? .65f : .18f),
                    position.z + std::sin(angle) * radius};
        p.target = target;
        p.transform.translate = p.origin;
        p.transform.rotate = {0, 0, angle};
        const bool streak = !inward && i % 3 == 0;
        const float size = i % 6 == 0 ? .24f : .10f + unit(random_) * .06f;
        p.baseScale = streak ? Vector3{.025f, .26f + unit(random_) * .18f, 1} : Vector3{size, size, 1};
        p.transform.scale = p.baseScale;
        p.velocity = {std::cos(angle) * (star ? .023f : .018f), .012f + unit(random_) * (star ? .03f : .02f),
                      std::sin(angle) * (star ? .023f : .018f)};
        p.color = color;
        if (star && i % 4 == 1) {
            p.color = {.16f, .65f, 1, .48f};
        } else if (star && i % 4 == 2) {
            p.color = {.80f, .32f, .85f, .42f};
        }
        p.initialAlpha = p.color.w;
        p.lifeTime = -(inward ? (i / 3) * .018f : (i % 4) * .045f);
        p.maxTime = star ? .75f + unit(random_) * .4f : .65f + unit(random_) * .2f;
        p.shape = effect == AdventureEffect::Undo ? ParticleShape::kAssembly
                  : streak                        ? ParticleShape::kStreak
                                                  : ParticleShape::kStar;
        Particles().push_back(p);
    }
    // 二重・三重のリングを時間差で広げる。地面や空中へ固定し、視点で向きを変えない。
    const int rings = star ? 3 : 2;
    for (int i = 0; i < rings && Particles().size() < kMaxParticles; ++i) {
        Particle ring{};
        ring.type = Particle::Type::Ring;
        ring.adventure = static_cast<int>(effect);
        ring.worldAligned = true;
        ring.origin = position;
        ring.transform.translate = {position.x, position.y + .04f + (star ? i * .12f : i * .04f), position.z};
        ring.transform.rotate = star ? Vector3{.65f + i * .55f, i * .8f, .2f} : Vector3{Math::kHalfPi, 0, 0};
        const float size = .65f + i * .25f;
        ring.baseScale = {size, size, 1};
        ring.transform.scale = ring.baseScale;
        ring.color = i % 2 == 0 ? color : Vector4{.55f, .85f, 1, .45f};
        ring.initialAlpha = star ? .27f : .34f;
        ring.lifeTime = -i * .10f;
        ring.maxTime = star ? .85f : .52f;
        Particles().push_back(ring);
    }
    // シャボン玉の破裂はカメラを向く薄い輪。地面のリングとは向きを分ける。
    if (effect == AdventureEffect::Collect && Particles().size() < kMaxParticles) {
        Particle shell{};
        shell.type = Particle::Type::Adventure;
        shell.adventure = static_cast<int>(effect);
        shell.origin = position;
        shell.target = position;
        shell.transform.translate = position;
        shell.baseScale = {.65f, .65f, 1};
        shell.transform.scale = shell.baseScale;
        shell.color = {.55f, .85f, 1, .36f};
        shell.initialAlpha = shell.color.w;
        shell.maxTime = .3f;
        shell.shape = ParticleShape::kBubbleRing;
        Particles().push_back(shell);
    }
    // 配置は周囲のかけらを集めてから、光柱と光筋を重ねて完成を示す。
    if (effect == AdventureEffect::Place) {
        for (int i = 0; i < 20 && Particles().size() < kMaxParticles; ++i) {
            const float angle = i * Math::kTwoPi / 20 + unit(random_) * .2f;
            const float radius = .9f + unit(random_) * .5f;
            Particle chip{};
            chip.type = Particle::Type::Adventure;
            chip.adventure = static_cast<int>(effect);
            chip.origin = {position.x + std::cos(angle) * radius, position.y + unit(random_) * .8f,
                           position.z + std::sin(angle) * radius};
            chip.target = {position.x + std::cos(angle) * .35f, position.y + .15f + (i % 3) * .25f,
                           position.z + std::sin(angle) * .35f};
            chip.transform.translate = chip.origin;
            chip.phase = angle;
            chip.baseScale = {.09f, .09f, 1};
            chip.transform.scale = chip.baseScale;
            chip.color = i % 3 == 0 ? Vector4{.95f, .65f, .22f, .55f} : Vector4{.2f, .75f, 1, .55f};
            chip.initialAlpha = chip.color.w;
            chip.lifeTime = -(i % 4) * .035f;
            chip.maxTime = .5f;
            chip.shape = ParticleShape::kAssembly;
            Particles().push_back(chip);
        }
        for (int i = 0; i < 3 && Particles().size() < kMaxParticles; ++i) {
            Particle pillar{};
            pillar.type = Particle::Type::Cylinder;
            pillar.adventure = static_cast<int>(effect);
            pillar.baseScale = {.62f + i * .15f, .55f + i * .32f, .62f + i * .15f};
            pillar.transform.scale = pillar.baseScale;
            pillar.transform.translate = position;
            pillar.color = i == 1 ? Vector4{.30f, .85f, 1, 1} : color;
            pillar.initialAlpha = .12f;
            pillar.lifeTime = -i * .09f;
            pillar.maxTime = .52f;
            Particles().push_back(pillar);
        }
        for (int i = 0; i < 12 && Particles().size() < kMaxParticles; ++i) {
            const float angle = i * .5235988f;
            Particle ray{};
            ray.type = Particle::Type::Adventure;
            ray.adventure = static_cast<int>(effect);
            ray.origin = {position.x + std::cos(angle) * .65f, position.y, position.z + std::sin(angle) * .65f};
            ray.transform.translate = ray.origin;
            ray.baseScale = {.022f, .32f, 1};
            ray.transform.scale = ray.baseScale;
            ray.velocity = {0, .035f, 0};
            ray.color = {.35f, .8f, 1, .46f};
            ray.initialAlpha = ray.color.w;
            ray.lifeTime = -(i % 3) * .06f;
            ray.maxTime = .6f;
            ray.shape = ParticleShape::kStreak;
            Particles().push_back(ray);
        }
    }
}

// 大きな輪や光は使わず、鈍い石色の小片と柔らかな砂埃を同じ発生点に重ねる。
void ParticleManager::EmitStoneDebris(const Vector3 &position, const Vector3 &motion, float strength, bool emitStones) {
    std::uniform_real_distribution<float> unit(0, 1);
    strength = std::clamp(strength, .5f, 1.5f);
    // 柔らかな粉塵は上へ漂わせ、石片とは寿命と動きを分ける。
    const int dustCount = strength > emission_.turnDustThreshold ? 2 : 1;
    for (int i = 0; i < dustCount && Particles().size() < kMaxParticles; ++i) {
        Particle particle{};
        particle.type = Particle::Type::Dust;
        particle.origin = {position.x + (unit(random_) - .5f) * emission_.turnDustSpread,
                           position.y + emission_.turnDustHeight,
                           position.z + (unit(random_) - .5f) * emission_.turnDustSpread};
        particle.transform.translate = particle.origin;
        const float size = (emission_.turnDustSize + unit(random_) * emission_.turnDustSizeSpread) * strength;
        particle.baseScale = {size * emission_.turnDustStretch, size, 1};
        particle.transform.scale = particle.baseScale;
        particle.velocity = {motion.x * emission_.turnDustFollow,
                             emission_.turnDustRise + unit(random_) * emission_.turnDustRiseSpread,
                             motion.z * emission_.turnDustFollow};
        particle.phase = unit(random_) * Math::kTwoPi;
        const float shade = emission_.turnDustShade + unit(random_) * emission_.turnDustShadeSpread;
        particle.color = {.68f * shade, .64f * shade, .54f * shade, .40f};
        particle.initialAlpha = particle.color.w;
        particle.maxTime = emission_.turnDustLife + unit(random_) * emission_.turnDustLifeSpread;
        particle.shape = ParticleShape::kDust;
        Particles().push_back(particle);
    }
    // 表面の埃からは石を出さず、落石は外縁の発生点だけに限定する。
    const int stoneCount = emitStones ? (strength > emission_.turnStoneThreshold ? 2 : 1) : 0;
    for (int i = 0; i < stoneCount && Particles().size() < kMaxParticles; ++i) {
        Particle particle{};
        particle.type = Particle::Type::Debris;
        particle.origin = {position.x, position.y - emission_.turnStoneDrop, position.z};
        particle.transform.translate = particle.origin;
        const float size = emission_.turnStoneSize + unit(random_) * emission_.turnStoneSizeSpread;
        particle.baseScale = {
            size, size * (emission_.turnStoneStretch + unit(random_) * emission_.turnStoneStretchSpread), 1};
        particle.transform.scale = particle.baseScale;
        particle.velocity = {motion.x + (unit(random_) - .5f) * emission_.turnStoneScatter,
                             -emission_.turnStoneFall - unit(random_) * emission_.turnStoneFallSpread,
                             motion.z + (unit(random_) - .5f) * emission_.turnStoneScatter};
        particle.phase = unit(random_) * Math::kTwoPi;
        const float shade = .75f + unit(random_) * .25f;
        particle.color = {.52f * shade, .49f * shade, .42f * shade, .95f};
        particle.initialAlpha = particle.color.w;
        particle.maxTime = emission_.turnStoneLife + unit(random_) * emission_.turnStoneLifeSpread;
        particle.shape = ParticleShape::kStone;
        Particles().push_back(particle);
    }
}

} // namespace Engine
