#include "../Stage/StageParticleCollisionWorld.h"
#include "MathConstants.h"
#include "WeatherRuntimeController.h"

#include <algorithm>

#include "WeatherPresetManager.h"
#include "ParticleManager.h"
#include "StageMap.h"
#include "TextureManager.h"

// 選択中の天候と地形に合わせ、雨・雪・嵐の発生条件を更新する。
bool WeatherRuntimeController::Update(const UpdateContext &context) {
    const WeatherPreset *preset = WeatherPresetManager::GetInstance().GetPresetByName(context.presetName);
    if (preset) {
        auto emitter = context.particles.GetWeatherEmitter();
        auto cloudEmitter = context.particles.GetAmbientCloudEmitter();
        const bool startClouds = !cloudEmitter.active;
        const bool usesStormPreset = !preset->stormPreset.empty() && !context.suppressPresetStorm;

        if (--cloudHeightRefreshFrames_ <= 0) {
            cachedStageTopSurfaceY_ = FindHighestStageSurfaceY(context.stage);
            cloudHeightRefreshFrames_ = 30;
        }

        const float minimumCloudHeight = cachedStageTopSurfaceY_ + preset->cloudAltitudeOffset;
        cloudEmitter.active = preset->cloudEnabled && !usesStormPreset && !context.suppressPresetStorm;
        cloudEmitter.center = {context.focusPosition.x, 0.0f, context.focusPosition.z};
        cloudEmitter.minimumHeight = minimumCloudHeight;
        cloudEmitter.heightRange = 3.5f;
        cloudEmitter.areaX = (std::max)(18.0f, preset->emitSize.x * 0.5f);
        cloudEmitter.areaZ = (std::max)(18.0f, preset->emitSize.z * 0.5f);
        cloudEmitter.emitRate = preset->cloudDensity;
        cloudEmitter.size = preset->cloudSize;
        cloudEmitter.color = preset->cloudColor;
        cloudEmitter.depthParallax = false;
        if (context.presetName == "Diorama") {
            // A cloud sea below the miniature, with stable world-space parallax.
            cloudEmitter.center = {7.5f, 0, 24};
            cloudEmitter.minimumHeight = -5;
            cloudEmitter.heightRange = 3;
            cloudEmitter.areaX = 28;
            cloudEmitter.areaZ = 16;
            cloudEmitter.life = 40;
            cloudEmitter.speed = .012f;
            cloudEmitter.wispsPerEmission = 4;
            cloudEmitter.verticalScale = 1.2f;
            cloudEmitter.color.w = .16f;
            cloudEmitter.depthParallax = true;
            if (startClouds) {
                cloudEmitter.prewarmSeconds = 30;
            }
        }

        emitter.active = preset->particleEnabled && !usesStormPreset;
        if (usesStormPreset) {
            if (cachedStormPreset_ != preset->stormPreset) {
                cachedStormPreset_ = preset->stormPreset;
                if (context.loadStormPreset) {
                    context.loadStormPreset(preset->stormPreset);
                }
                context.particles.SetStormActive(true, {0.0f, 0.0f, 0.0f});
            }
            context.particles.SetStormCenter({context.focusPosition.x, 0.0f, context.focusPosition.z});
            context.particles.SetStormMinimumCloudHeight(minimumCloudHeight);
            stormActive_ = true;
        } else if (stormActive_ && !context.suppressPresetStorm) {
            StopStorm(context.particles);
        }

        if (emitter.active) {
            if (cachedPresetName_ != context.presetName || cachedParticleTexturePath_ != preset->particleTexture) {
                cachedPresetName_ = context.presetName;
                cachedParticleTexturePath_ = preset->particleTexture;
                cachedParticleTexture_ = context.textures.LoadTexture(preset->particleTexture);
                if (cachedParticleTexture_ != 0) {
                    context.particles.SetTexture(cachedParticleTexture_);
                }
            }
            emitter.emitRate = preset->emitRate;
            emitter.size = preset->emitSize;
            emitter.velocity = preset->velocity;
            emitter.velocityRandom = preset->velocityRandom;
            emitter.particleSize = preset->particleSize;
            emitter.particleLife = preset->particleLife;
            emitter.color = preset->particleColor;
            emitter.impactEffect = preset->impactEffect == "Rain" ? Engine::ParticleManager::WeatherImpactEffect::Rain
                                   : preset->impactEffect == "Snow"
                                       ? Engine::ParticleManager::WeatherImpactEffect::Snow
                                       : Engine::ParticleManager::WeatherImpactEffect::None;
            emitter.center = {0.0f, 15.0f, 0.0f};
            const auto *part = context.stage.GetCustomPart(1);
            if (context.presetName == "Snowy" && part && part->name == "RUIN-BRIDGE") {
                // Fit the existing snow to the small diorama. Fall particles use
                // per-frame velocities, whereas the saved preset is much faster.
                emitter.center = {0, 8, 0};
                emitter.size = {24, 10, 24};
                emitter.velocity = {-.025f, -.035f, .005f};
                emitter.velocityRandom = {.02f, .01f, .01f};
                emitter.particleSize = {.12f, .12f, .12f};
                emitter.particleLife = 6;
                emitter.emitRate = 100;
            }
        }

        context.particles.SetWeatherEmitter(emitter);
        context.particles.SetAmbientCloudEmitter(cloudEmitter);
    }

    const StageParticleCollisionWorld collisionWorld(context.stage);
    context.particles.Update(Engine::SimulationTime::kFixedDeltaSeconds, context.view, context.projection,
                             context.focusPosition, &collisionWorld);
    return context.particles.ConsumeStormLightningFlash();
}

// 嵐の粒子や音・雷の状態を止め、次の天候へ持ち越さないようにする。
void WeatherRuntimeController::StopStorm(Engine::ParticleManager &particles) {
    particles.SetStormActive(false);
    cachedStormPreset_.clear();
    stormActive_ = false;
}

// 指定した水平位置の地形を調べ、天候粒子が当たる最上面を求める。
float WeatherRuntimeController::FindHighestStageSurfaceY(const StageMap &stage) const {
    float highestSurface = 0.5f;
    for (int y = stage.GetHeight() - 1; y >= 0; --y) {
        for (int z = 0; z < stage.GetDepth(); ++z) {
            for (int x = 0; x < stage.GetWidth(); ++x) {
                const MapCell *cell = stage.GetCell(x, y, z);
                if (cell && cell->type != BlockType::None) {
                    return static_cast<float>(y) + 0.5f;
                }
            }
        }
    }
    return highestSurface;
}
