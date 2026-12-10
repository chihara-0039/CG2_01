#include "ParticleManager.h"
#include "MathConstants.h"
#include "IParticleCollisionWorld.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

namespace Engine {
// 嵐の有効状態を切り替え、雨や雷の発生状態を調整する。
void ParticleManager::SetStormActive(bool active, const Vector3 &center) {
    if (stormActive_ == active &&
        (!active || (stormCenter_.x == center.x && stormCenter_.y == center.y && stormCenter_.z == center.z))) {
        return;
    }
    stormActive_ = active;
    stormCenter_ = center;
    stormCloudEmitTimer_ = 0.18f;
    stormRainEmitTimer_ = 0.0f;
    stormWindEmitTimer_ = 0.0f;
    stormLightningTimer_ = 0.35f;
    stormLightningBurstTimer_ = 0.0f;
    stormLightningBurstsRemaining_ = 0;
    stormLightningFlash_ = false;

    if (!active) {
        Particles().remove_if([](const Particle &particle) {
            return particle.type == Particle::Type::StormCloud || particle.type == Particle::Type::StormRain ||
                   particle.type == Particle::Type::StormWind;
        });
    }
}

// 未処理の雷フラッシュを取り出し、同じ閃光の重複適用を防ぐ。
bool ParticleManager::ConsumeStormLightningFlash() {
    const bool flashed = stormLightningFlash_;
    stormLightningFlash_ = false;
    return flashed;
}

// プレイヤーの周囲へ、通常天候の雨・雪を発生させる。
void ParticleManager::UpdateWeatherEmitter(float deltaTime, const Vector3 &playerPos) {
    // 0. 天候エミッターの処理
    if (weatherEmitter_.active && weatherEmitter_.emitRate > 0.0f) {
        weatherEmitter_.emitTimer += deltaTime;
        float emitInterval = 1.0f / weatherEmitter_.emitRate;

        while (weatherEmitter_.emitTimer >= emitInterval) {
            weatherEmitter_.emitTimer -= emitInterval;

            if (Particles().size() < kMaxParticles) {
                std::uniform_real_distribution<float> distX(-weatherEmitter_.size.x / 2.0f,
                                                            weatherEmitter_.size.x / 2.0f);
                std::uniform_real_distribution<float> distY(-weatherEmitter_.size.y / 2.0f,
                                                            weatherEmitter_.size.y / 2.0f);
                std::uniform_real_distribution<float> distZ(-weatherEmitter_.size.z / 2.0f,
                                                            weatherEmitter_.size.z / 2.0f);

                std::uniform_real_distribution<float> randV(-1.0f, 1.0f);

                Particle p;
                p.transform.scale = weatherEmitter_.particleSize;
                p.transform.rotate = {0.0f, 0.0f, 0.0f};

                // プレイヤーの周囲に発生させる
                p.transform.translate = {playerPos.x + weatherEmitter_.center.x + distX(random_),
                                         playerPos.y + weatherEmitter_.center.y + distY(random_),
                                         playerPos.z + weatherEmitter_.center.z + distZ(random_)};

                p.velocity = {weatherEmitter_.velocity.x + randV(random_) * weatherEmitter_.velocityRandom.x,
                              weatherEmitter_.velocity.y + randV(random_) * weatherEmitter_.velocityRandom.y,
                              weatherEmitter_.velocity.z + randV(random_) * weatherEmitter_.velocityRandom.z};

                p.type = Particle::Type::Fall;
                p.velocityAligned = weatherEmitter_.impactEffect == WeatherImpactEffect::Rain;
                p.color = weatherEmitter_.color;
                p.initialAlpha = p.color.w;
                p.lifeTime = 0.0f;
                p.maxTime = weatherEmitter_.particleLife;
                Particles().push_back(p);
            }
        }
    }
}

// 背景雲の発生と初回の年齢分散を管理する。
void ParticleManager::UpdateAmbientCloudEmitter(float deltaTime) {
    // 通常天候の背景雲も、Tempest Stormと同じ雲用パーティクルで構成する。
    if (ambientCloudEmitter_.active && ambientCloudEmitter_.emitRate > 0.0f) {
        ambientCloudEmitter_.emitTimer += deltaTime;
        const float cloudInterval = 1.0f / (std::max)(ambientCloudEmitter_.emitRate, 0.01f);
        const float prewarmSeconds = (std::max)(ambientCloudEmitter_.prewarmSeconds, 0.0f);
        ambientCloudEmitter_.emitTimer += prewarmSeconds;
        ambientCloudEmitter_.prewarmSeconds = 0.0f;
        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        std::uniform_real_distribution<float> zeroOne(0.0f, 1.0f);
        while (ambientCloudEmitter_.emitTimer >= cloudInterval) {
            ambientCloudEmitter_.emitTimer -= cloudInterval;
            const float baseX = ambientCloudEmitter_.center.x + unit(random_) * ambientCloudEmitter_.areaX;
            const float baseZ = ambientCloudEmitter_.center.z + unit(random_) * ambientCloudEmitter_.areaZ;
            const float normalizedDepth = ambientCloudEmitter_.areaZ > 0.001f
                                              ? (baseZ - ambientCloudEmitter_.center.z) / ambientCloudEmitter_.areaZ
                                              : 0.0f;
            // カメラ側(-Z)ほど大きく、濃く、速くして雲の視差を作る。
            const float nearFactor =
                ambientCloudEmitter_.depthParallax ? std::clamp((1.0f - normalizedDepth) * 0.5f, 0.0f, 1.0f) : 0.5f;
            const float depthScale = ambientCloudEmitter_.depthParallax ? 0.62f + nearFactor * 0.92f : 1.0f;
            const float depthSpeed = ambientCloudEmitter_.depthParallax ? 0.48f + nearFactor * 1.18f : 1.0f;
            const float depthAlpha = ambientCloudEmitter_.depthParallax ? 0.58f + nearFactor * 0.42f : 1.0f;
            const int wispsPerCloud = std::clamp(ambientCloudEmitter_.wispsPerEmission, 1, 8);
            for (int i = 0; i < wispsPerCloud && Particles().size() < kMaxParticles; ++i) {
                const float scale = ambientCloudEmitter_.size * (0.72f + zeroOne(random_) * 0.72f) * depthScale;
                Particle cloud;
                cloud.type = Particle::Type::StormCloud;
                cloud.ambientCloud = true;
                cloud.transform.translate = {baseX + unit(random_) * 2.4f * ambientCloudEmitter_.size,
                                             ambientCloudEmitter_.minimumHeight +
                                                 zeroOne(random_) * ambientCloudEmitter_.heightRange +
                                                 unit(random_) * 0.45f,
                                             baseZ + unit(random_) * 1.8f * ambientCloudEmitter_.size};
                cloud.transform.scale = {(3.0f + zeroOne(random_) * 2.6f) * scale,
                                         (0.85f + zeroOne(random_) * 0.65f) * scale *
                                             (std::max)(ambientCloudEmitter_.verticalScale, 0.05f),
                                         1.0f};
                cloud.transform.rotate = {0.0f, 0.0f, unit(random_) * 0.08f};
                cloud.velocity = {ambientCloudEmitter_.speed * (0.72f + zeroOne(random_) * 0.55f) * depthSpeed, 0.0f,
                                  0.0f};
                cloud.color = ambientCloudEmitter_.color;
                cloud.color.w *= depthAlpha;
                cloud.initialAlpha = cloud.color.w;
                cloud.lifeTime = 0.0f;
                cloud.maxTime = ambientCloudEmitter_.life * (0.82f + zeroOne(random_) * 0.42f);
                // 初回だけ年齢を分散し、雲海全体が同時に出現・消滅しないようにする。
                if (prewarmSeconds > 0.0f) {
                    cloud.lifeTime = zeroOne(random_) * (std::min)(prewarmSeconds, cloud.maxTime * 0.90f);
                    cloud.transform.translate.x += cloud.velocity.x * cloud.lifeTime * 60.0f;
                }
                Particles().push_back(cloud);
            }
        }
    }
}

// 嵐の雲・雨・風と、間欠的な雷を発生させる。
void ParticleManager::UpdateStormEmitter(float deltaTime) {
    // 暴風雷: 雲・雨・風を継続生成し、間欠的に枝分かれ雷を落とす。
    if (stormActive_) {
        auto pushStormParticle = [&](Particle::Type type, const Vector3 &position, const Vector3 &scale,
                                     const Vector3 &velocity, const Vector4 &color, float life, float rotateZ = 0.0f) {
            if (Particles().size() >= kMaxParticles) {
                return;
            }
            Particle particle;
            particle.type = type;
            particle.transform.translate = position;
            particle.transform.scale = scale;
            particle.transform.rotate = {0.0f, 0.0f, rotateZ};
            particle.velocity = velocity;
            particle.color = color;
            particle.initialAlpha = color.w;
            particle.lifeTime = 0.0f;
            particle.maxTime = life;
            Particles().push_back(particle);
        };

        std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
        std::uniform_real_distribution<float> zeroOne(0.0f, 1.0f);
        const StormEffectSettings &storm = stormSettings_;

        stormCloudEmitTimer_ += deltaTime;
        const float cloudInterval = 1.0f / (std::max)(storm.cloudEmitRate, 0.1f);
        while (stormCloudEmitTimer_ >= cloudInterval) {
            stormCloudEmitTimer_ -= cloudInterval;
            constexpr int kCloudWispsPerEmission = 3;
            const float baseCloudX = storm.randomizeCloudPosition ? unit(random_) * storm.cloudAreaX : 0.0f;
            const float baseCloudZ = storm.randomizeCloudPosition ? unit(random_) * storm.cloudAreaZ : 0.0f;
            const float baseCloudY =
                (std::max)(stormCenter_.y + storm.cloudHeight, stormMinimumCloudHeight_) + zeroOne(random_) * 1.4f;
            for (int wisp = 0; wisp < kCloudWispsPerEmission; ++wisp) {
                const float cloudScale = storm.randomizeCloudSize ? 0.78f + zeroOne(random_) * 0.95f : 1.0f;
                const float localSpreadX = unit(random_) * storm.cloudSize * (0.42f + zeroOne(random_) * 0.34f);
                const float localSpreadY = unit(random_) * storm.cloudSize * 0.18f;
                const float localSpreadZ = unit(random_) * storm.cloudSize * (0.30f + zeroOne(random_) * 0.30f);
                Vector4 mistColor = storm.cloudColor;
                mistColor.w *= 0.54f + zeroOne(random_) * 0.28f;
                pushStormParticle(
                    Particle::Type::StormCloud,
                    {stormCenter_.x + baseCloudX + localSpreadX, baseCloudY + localSpreadY,
                     stormCenter_.z + baseCloudZ + localSpreadZ},
                    {(3.2f + zeroOne(random_) * 3.4f) * cloudScale * storm.cloudSize,
                     (1.0f + zeroOne(random_) * 1.15f) * cloudScale * storm.cloudSize, 1.0f},
                    {0.0025f + zeroOne(random_) * 0.0065f, unit(random_) * 0.0009f, unit(random_) * 0.0022f}, mistColor,
                    storm.cloudLife * (0.85f + zeroOne(random_) * 0.55f), unit(random_) * 0.26f);
            }
        }

        stormRainEmitTimer_ += deltaTime;
        const float rainInterval = 1.0f / (std::max)(storm.rainEmitRate, 0.1f);
        while (stormRainEmitTimer_ >= rainInterval) {
            stormRainEmitTimer_ -= rainInterval;
            const float rainX = storm.randomizeRainPosition ? unit(random_) * storm.rainAreaX : 0.0f;
            const float rainZ = storm.randomizeRainPosition ? unit(random_) * storm.rainAreaZ : 0.0f;
            const float rainSpeedVariation = storm.randomizeRainSpeed ? 0.78f + zeroOne(random_) * 0.44f : 1.0f;
            const float rainSpawnBaseY = (std::max)(stormCenter_.y + 2.0f, stormMinimumCloudHeight_ - 5.0f);
            pushStormParticle(
                Particle::Type::StormRain,
                {stormCenter_.x + rainX, rainSpawnBaseY + zeroOne(random_) * 5.5f, stormCenter_.z + rainZ},
                {0.018f, (0.42f + zeroOne(random_) * 0.48f) * storm.rainLength, 1.0f},
                {(0.027f + zeroOne(random_) * 0.009f) * storm.rainSpeed * rainSpeedVariation,
                 -0.132f * storm.rainSpeed * rainSpeedVariation, unit(random_) * 0.004f},
                storm.rainColor, 0.9f + zeroOne(random_) * 0.65f, -0.14f);
        }

        stormWindEmitTimer_ += deltaTime;
        const float windInterval = 1.0f / (std::max)(storm.windEmitRate, 0.1f);
        while (stormWindEmitTimer_ >= windInterval) {
            stormWindEmitTimer_ -= windInterval;
            pushStormParticle(
                Particle::Type::StormWind,
                {stormCenter_.x - storm.rainAreaX + zeroOne(random_) * 2.0f,
                 stormCenter_.y + 0.4f + zeroOne(random_) * 3.8f, stormCenter_.z + unit(random_) * storm.rainAreaZ},
                {0.026f + zeroOne(random_) * 0.025f, (1.2f + zeroOne(random_) * 2.2f) * storm.windLength, 1.0f},
                {(0.075f + zeroOne(random_) * 0.055f) * storm.windSpeed, 0.002f + unit(random_) * 0.003f,
                 unit(random_) * 0.003f},
                storm.windColor, 1.1f + zeroOne(random_) * 0.7f, Math::kHalfPi);
        }

        stormLightningTimer_ -= deltaTime;
        stormLightningBurstTimer_ -= deltaTime;
        bool emitLightningGroup = false;
        if (stormLightningBurstsRemaining_ > 0 && stormLightningBurstTimer_ <= 0.0f) {
            emitLightningGroup = true;
            --stormLightningBurstsRemaining_;
            stormLightningBurstTimer_ = (std::max)(storm.lightningBurstInterval, 0.02f);
        } else if (stormLightningTimer_ <= 0.0f) {
            emitLightningGroup = true;
            const int configuredBurstCount = std::clamp(storm.lightningBurstCount, 1, 12);
            const int burstCount =
                storm.randomizeLightningBurstCount
                    ? (std::min)(configuredBurstCount,
                                 1 + static_cast<int>(zeroOne(random_) * static_cast<float>(configuredBurstCount)))
                    : configuredBurstCount;
            stormLightningBurstsRemaining_ = burstCount - 1;
            stormLightningBurstTimer_ = (std::max)(storm.lightningBurstInterval, 0.02f);

            const float minInterval = (std::min)(storm.lightningIntervalMin, storm.lightningIntervalMax);
            const float maxInterval = (std::max)(storm.lightningIntervalMin, storm.lightningIntervalMax);
            const float frequency = (std::max)(storm.lightningFrequency, 0.05f);
            const float nextInterval = storm.randomizeLightningInterval
                                           ? minInterval + zeroOne(random_) * (maxInterval - minInterval)
                                           : (minInterval + maxInterval) * 0.5f;
            stormLightningTimer_ =
                nextInterval / frequency + storm.lightningBurstInterval * static_cast<float>(burstCount - 1);
        }

        if (emitLightningGroup) {
            const int simultaneousCount = std::clamp(storm.lightningSimultaneousCount, 1, 8);
            for (int strikeIndex = 0; strikeIndex < simultaneousCount; ++strikeIndex) {
                HitEffectSettings lightning;
                // One shared energy value keeps each strike visually coherent: small bolts are
                // short/thin/dim, while rare large bolts grow longer, thicker and brighter.
                const float energy = storm.randomizeLightningSize ? zeroOne(random_) : 0.5f;
                const auto rangedScale = [energy](float a, float b, float curve = 1.0f) {
                    const float lo = (std::min)(a, b);
                    const float hi = (std::max)(a, b);
                    return lo + (hi - lo) * std::pow(energy, curve);
                };
                const float sizeScale = storm.randomizeLightningSize
                                            ? rangedScale(storm.lightningSizeRandomMin, storm.lightningSizeRandomMax)
                                            : 1.0f;
                const float lengthScale =
                    storm.randomizeLightningSize
                        ? rangedScale(storm.lightningLengthRandomMin, storm.lightningLengthRandomMax, 0.85f)
                        : 1.0f;
                const float widthScale =
                    storm.randomizeLightningSize
                        ? rangedScale(storm.lightningWidthRandomMin, storm.lightningWidthRandomMax, 1.35f)
                        : 1.0f;
                const float coreScale = storm.randomizeLightningSize ? rangedScale(storm.lightningCoreRandomMin,
                                                                                   storm.lightningCoreRandomMax, 1.15f)
                                                                     : 1.0f;
                lightning.brightness = 2.4f * (0.68f + energy * 0.48f);
                lightning.lifeScale = 1.15f;
                lightning.size = storm.lightningStrikeSize * sizeScale;
                lightning.slashCount = 1;
                lightning.slashSpread = 0.2f;
                lightning.sparkCount = std::clamp(static_cast<int>(18.0f * coreScale), 5, 48);
                lightning.sparkSpeed = 1.8f;
                lightning.sparkLength = 1.4f * coreScale;
                lightning.ringPower = 0.0f;
                lightning.corePower = 0.18f * coreScale;
                lightning.crossPower = 0.0f;
                lightning.pillarPower = 0.0f;
                lightning.lightningCount = storm.lightningCount;
                lightning.lightningSegments = storm.lightningSegments;
                lightning.lightningLength = storm.lightningLength * lengthScale;
                lightning.lightningSpread = storm.lightningSpread;
                lightning.lightningPower = storm.lightningPower * (0.72f + energy * 0.53f);
                lightning.lightningWidth = storm.lightningWidth * widthScale;
                lightning.lightningGlowWidth = storm.lightningGlowWidth;
                lightning.lightningGlowOpacity = storm.lightningGlowOpacity;
                lightning.lightningBranchCount = storm.lightningBranchCount;
                if (storm.randomizeLightningBranchCount && storm.lightningBranchCount > 0) {
                    lightning.lightningBranchCount =
                        (std::min)(storm.lightningBranchCount,
                                   1 + static_cast<int>(zeroOne(random_) *
                                                        static_cast<float>(storm.lightningBranchCount)));
                }
                lightning.lightningBranchLength = storm.lightningBranchLength;
                lightning.lightningBranchSpread = storm.lightningBranchSpread;
                lightning.lightningBranchWidth = storm.lightningBranchWidth;
                lightning.lightningMode = 3;
                lightning.lightningDirection = -1.5707963f;
                lightning.lightningDirectionSpread = 0.16f;
                lightning.randomizeDirection = storm.randomizeLightningDirection;
                lightning.lightningColor = storm.lightningColor;
                lightning.lightningGlowColor = storm.lightningGlowColor;
                lightning.coreColor = storm.lightningColor;
                lightning.sparkColor = storm.lightningColor;
                lightning.sparkSecondaryColor = {0.88f, 0.94f, 1.0f, 1.0f};

                const float groupOffsetX = strikeIndex > 0 ? unit(random_) * storm.lightningSimultaneousSpread : 0.0f;
                const float groupOffsetZ = strikeIndex > 0 ? unit(random_) * storm.lightningSimultaneousSpread : 0.0f;
                const float lightningCloudY =
                    (std::max)(stormCenter_.y + storm.cloudHeight + 1.2f, stormMinimumCloudHeight_ + 1.2f);
                const Vector3 lightningOrigin = {
                    stormCenter_.x + (storm.randomizeLightningPosition ? unit(random_) * storm.lightningAreaX : 0.0f) +
                        groupOffsetX,
                    lightningCloudY + zeroOne(random_) * 0.8f,
                    stormCenter_.z + (storm.randomizeLightningPosition ? unit(random_) * storm.lightningAreaZ : 0.0f) +
                        groupOffsetZ};
                stormLightningPosition_ = {lightningOrigin.x, stormCenter_.y + 0.45f, lightningOrigin.z};
                stormLightningPowerScale_ = 0.35f + energy * 1.15f;
                EmitHitEffect(lightningOrigin, lightning);
                stormLightningFlash_ = true;
            }
        }
    }
}

} // namespace Engine
