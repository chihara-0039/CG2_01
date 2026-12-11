#include "ParticleManager.h"
#include "HResult.h"
#include "MathConstants.h"
#include <cstring>
#include "GraphicsHelpers.h"
#include <array>
#include <functional>
#include "IParticleCollisionWorld.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

#include "ParticleMotion.h"

namespace Engine {
// 粒子の発生・更新・描画を準備し、初期値と必要なリソースを設定する。
void ParticleManager::Initialize(DirectXCommon *dxCommon, TextureManager *textureManager) {
    assert(dxCommon);
    dxCommon_ = dxCommon;
    textureManager_ = textureManager;

    // 1. テクスチャ読み込み (デフォルト)
    textureHandle_ = textureManager_->LoadTexture("Resources/UI/inventory/white.png");
    CreateParticleGroup(kDefaultParticleGroupName, textureHandle_);

    // 2. パイプライン生成
    CreateRootSignature();
    CreatePipelineState();

    // 3. メッシュ生成
    CreateMesh();
    CreateRingMesh();
    CreateCylinderMesh();

    // 粒の形状ごとに、同じ規則でインスタンス転送先を用意する。
    CreateInstanceBuffer(instancingBuffer_, instancingDataMapped_, instancingBufferView_);
    CreateInstanceBuffer(cloudInstancingBuffer_, cloudInstancingDataMapped_, cloudInstancingBufferView_);
    CreateInstanceBuffer(ringInstancingBuffer_, ringInstancingDataMapped_, ringInstancingBufferView_);
    CreateInstanceBuffer(cylinderInstancingBuffer_, cylinderInstancingDataMapped_, cylinderInstancingBufferView_);

    CreateGPUParticleResources();
    CreateGPUParticlePipeline();
}

// 発生、物理更新、描画データ作成の順番を管理する。
void ParticleManager::Update(float deltaTime, const Matrix4x4 &viewMatrix, const Matrix4x4 &projectionMatrix,
                             const Vector3 &playerPos, const IParticleCollisionWorld *collisionWorld) {
    UpdateGPUEmitter(deltaTime);
    UpdateWeatherEmitter(deltaTime, playerPos);
    UpdateAmbientCloudEmitter(deltaTime);
    UpdateStormEmitter(deltaTime);
    UpdateCpuParticles(deltaTime, collisionWorld);
    BuildInstanceData(viewMatrix, projectionMatrix);
}

// GPU射出の時刻を進め、Compute Shaderへ渡す発生フラグを決める。
void ParticleManager::UpdateGPUEmitter(float deltaTime) {
    // GPU Particle用Emitterの更新。
    // CPU側では「このフレームに射出してよいか」だけ判定し、実際のParticle生成はCSで行う。
    gpuParticlePerFrame_.time += deltaTime;
    gpuParticlePerFrame_.deltaTime = deltaTime;
    gpuParticleEmitter_.frequencyTime += deltaTime;
    gpuParticleEmitter_.emit = 0;
    if (gpuParticleEmitter_.frequencyTime >= gpuParticleEmitter_.frequency) {
        gpuParticleEmitter_.frequencyTime -= gpuParticleEmitter_.frequency;
        gpuParticleEmitter_.emit = 1;
    }
}

// 寿命、移動、地面への衝突、色の減衰を順に適用する。
void ParticleManager::UpdateCpuParticles(float deltaTime, const IParticleCollisionWorld *collisionWorld) {
    // 1. パーティクル更新。グループごとに寿命・座標・衝突を処理する。
    for (auto &[groupName, group] : particleGroups_) {
        (void)groupName;
        for (auto it = group.particles.begin(); it != group.particles.end();) {
            it->lifeTime += deltaTime;
            // 負の寿命は発生待ち。複数の層を少しずつずらして開かせる。
            if (it->lifeTime < 0) {
                ++it;
                continue;
            }
            if (it->lifeTime >= it->maxTime) {
                it = group.particles.erase(it);
                continue;
            }

            float oldY = it->transform.translate.y;

            SelectParticleMotion(*it).Update(*it, deltaTime, motionTuning_);
            if (it->ambientCloud && ambientCloudEmitter_.areaX > 0.0f) {
                // 風で雲海が片側へ流れ切らないよう、画面外の端で循環させる。
                const float left = ambientCloudEmitter_.center.x - ambientCloudEmitter_.areaX;
                const float width = ambientCloudEmitter_.areaX * 2.0f;
                float &x = it->transform.translate.x;
                x -= std::floor((x - left) / width) * width;
            }

            if (it->type == Particle::Type::StormRain) {
                bool hitGround = false;
                float impactY = stormCenter_.y + 0.14f;

                if (collisionWorld) {
                    if (const auto height = collisionWorld->FindImpactHeight(it->transform.translate, oldY)) {
                        hitGround = true;
                        impactY = *height;
                    }
                } else if (it->transform.translate.y <= stormCenter_.y + 0.12f) {
                    hitGround = true;
                }

                if (hitGround) {
                    Vector3 splashPosition = it->transform.translate;
                    splashPosition.y = impactY;
                    EmitStormRainSplash(splashPosition, it->color);
                    it = group.particles.erase(it);
                    continue;
                }
            }

            if (!it->adventure && it->type == Particle::Type::Ring) {
                float t = it->lifeTime / it->maxTime;
                float ringScale = 0.25f + 1.8f * t;
                it->transform.scale = {ringScale, ringScale, 1.0f};
            } else if (!it->adventure && it->type == Particle::Type::Cylinder) {
                float t = it->lifeTime / it->maxTime;
                float radiusScale = 0.7f + 0.6f * t;
                float heightScale = 0.8f + 0.4f * t;
                it->transform.scale = {radiusScale, heightScale, radiusScale};
            }

            // 当たり判定 (StageMapとの衝突判定)
            if (it->type == Particle::Type::Fall && collisionWorld) {
                if (const auto impactHeight = collisionWorld->FindImpactHeight(it->transform.translate, oldY)) {
                    // 天候ごとに専用の着地表現を生成して元のパーティクルを消滅させる。
                    Vector3 splashPos = it->transform.translate;
                    splashPos.y = *impactHeight;
                    // 接触時に呼ぶエミッターは登録表で選び、更新ループを分岐させない。
                    using Impact = decltype(&ParticleManager::EmitStormRainSplash);
                    static constexpr std::array<Impact, 3> kImpacts{
                        {nullptr, &ParticleManager::EmitStormRainSplash, &ParticleManager::EmitSnowImpact}};
                    const auto impact = static_cast<size_t>(weatherEmitter_.impactEffect);
                    if (impact < kImpacts.size() && kImpacts[impact]) {
                        std::invoke(kImpacts[impact], *this, splashPos, it->color);
                    }
                    it = group.particles.erase(it);
                    continue;
                }
            }

            // フェードアウト
            float normalizedLife = it->lifeTime / it->maxTime;
            float alpha =
                it->type == Particle::Type::StormCloud ? std::sin(normalizedLife * Math::kPi) : 1.0f - normalizedLife;
            if (it->ambientCloud) {
                const float fadeIn = std::clamp(normalizedLife / 0.08f, 0.0f, 1.0f);
                const float fadeOut = std::clamp((1.0f - normalizedLife) / 0.16f, 0.0f, 1.0f);
                alpha = fadeIn * fadeIn * (3.0f - 2.0f * fadeIn) * fadeOut * fadeOut * (3.0f - 2.0f * fadeOut);
            }
            if (it->adventure != 0 || it->type == Particle::Type::Dust || it->type == Particle::Type::Accent) {
                const float fadeIn = std::clamp(normalizedLife / .08f, 0.0f, 1.0f);
                const float fadeOut = std::clamp((1 - normalizedLife) / .45f, 0.0f, 1.0f);
                alpha = fadeIn * fadeIn * (3 - 2 * fadeIn) * fadeOut * fadeOut * (3 - 2 * fadeOut);
            }
            it->color.w = it->initialAlpha * alpha;

            ++it;
        }
    }
}

void ParticleManager::Emit(const Vector3 &pos, uint32_t count) {
    Emit(kDefaultParticleGroupName, pos, count);
}

// 発生数・位置・速度などから、新しいパーティクルを追加する。
void ParticleManager::Emit(const std::string &groupName, const Vector3 &pos, uint32_t count) {
    ParticleGroup &group =
        particleGroups_.contains(groupName) ? particleGroups_.at(groupName) : GetDefaultParticleGroup();

    std::uniform_real_distribution<float> distRotate(-3.14159265f, Math::kPi);
    std::uniform_real_distribution<float> distScale(0.4f, 1.5f);
    std::uniform_real_distribution<float> distColor(0.7f, 1.0f);
    std::uniform_real_distribution<float> distTime(0.18f, 0.35f);
    std::uniform_real_distribution<float> distOffset(-0.2f, 0.2f);

    if (group.particles.size() < kMaxParticles) {
        Particle cylinder;
        cylinder.type = Particle::Type::Cylinder;
        cylinder.transform.scale = {0.7f, 0.8f, 0.7f};
        cylinder.transform.rotate = {0.0f, distRotate(random_), 0.0f};
        cylinder.transform.translate = {pos.x, pos.y - 0.05f, pos.z};
        cylinder.velocity = {0.0f, 0.0f, 0.0f};
        cylinder.color = {0.35f, 0.55f, 1.0f, 0.28f};
        cylinder.initialAlpha = cylinder.color.w;
        cylinder.lifeTime = 0.0f;
        cylinder.maxTime = 0.45f;
        group.particles.push_back(cylinder);
    }

    if (group.particles.size() < kMaxParticles) {
        Particle ring;
        ring.type = Particle::Type::Ring;
        ring.transform.scale = {0.25f, 0.25f, 1.0f};
        ring.transform.rotate = {0.0f, 0.0f, distRotate(random_)};
        ring.transform.translate = pos;
        ring.velocity = {0.0f, 0.0f, 0.0f};
        ring.color = {1.0f, 0.9f, 0.45f, 0.75f};
        ring.initialAlpha = ring.color.w;
        ring.lifeTime = 0.0f;
        ring.maxTime = 0.35f;
        group.particles.push_back(ring);
    }

    for (uint32_t i = 0; i < count; ++i) {
        if (group.particles.size() >= kMaxParticles) {
            return;
        }

        Particle p;
        p.type = Particle::Type::Splash;
        p.transform.scale = {0.05f, distScale(random_), 1.0f};
        p.transform.rotate = {0.0f, 0.0f, distRotate(random_)};
        p.transform.translate = {pos.x + distOffset(random_), pos.y + distOffset(random_), pos.z + distOffset(random_)};
        p.velocity = {0.0f, 0.0f, 0.0f};
        p.color = {distColor(random_), distColor(random_), distColor(random_), 1.0f};
        p.initialAlpha = p.color.w;
        p.lifeTime = 0.0f;
        p.maxTime = distTime(random_);
        group.particles.push_back(p);
    }
}

// 同じテクスチャと描画方式を使う粒子のグループを登録する。
void ParticleManager::CreateParticleGroup(const std::string &groupName, uint32_t textureHandle) {
    if (groupName.empty()) {
        return;
    }

    ParticleGroup &group = particleGroups_[groupName];
    group.textureHandle = textureHandle != 0 ? textureHandle : textureHandle_;
}

// パーティクルグループが使うテクスチャを切り替える。
void ParticleManager::SetTexture(const std::string &groupName, uint32_t textureHandle) {
    if (groupName.empty()) {
        return;
    }

    ParticleGroup &group = particleGroups_[groupName];
    group.textureHandle = textureHandle;
}

// 標準の粒子グループを取得し、未作成なら準備する。
ParticleManager::ParticleGroup &ParticleManager::GetDefaultParticleGroup() {
    ParticleGroup &group = particleGroups_[kDefaultParticleGroupName];
    if (group.textureHandle == 0) {
        group.textureHandle = textureHandle_;
    }
    return group;
}

// 標準の粒子グループを取得し、未作成なら準備する。
const ParticleManager::ParticleGroup &ParticleManager::GetDefaultParticleGroup() const {
    auto it = particleGroups_.find(kDefaultParticleGroupName);
    assert(it != particleGroups_.end());
    return it->second;
}

std::list<Particle> &ParticleManager::Particles() {
    return GetDefaultParticleGroup().particles;
}

const std::list<Particle> &ParticleManager::Particles() const {
    return GetDefaultParticleGroup().particles;
}

// 粒子用のCPU書込バッファを生成する。サイズ以外の生成条件を共有する。
void ParticleManager::CreateUploadBuffer(UINT bytes, Microsoft::WRL::ComPtr<ID3D12Resource> &buffer) {
    auto heap = GraphicsHelpers::HeapProperties(D3D12_HEAP_TYPE_UPLOAD);
    auto description = GraphicsHelpers::BufferDescription(bytes);
    const HRESULT result = dxCommon_->GetDevice()->CreateCommittedResource(
        &heap, D3D12_HEAP_FLAG_NONE, &description, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer));
    Engine::CheckHResult(result, __func__);
}
// 継続的に書き込むインスタンスバッファはMapしたまま保持する。
void ParticleManager::CreateInstanceBuffer(Microsoft::WRL::ComPtr<ID3D12Resource> &buffer, InstanceData *&mapped,
                                           D3D12_VERTEX_BUFFER_VIEW &view) {
    const UINT size = sizeof(InstanceData) * kMaxParticles;
    CreateUploadBuffer(size, buffer);
    buffer->Map(0, nullptr, reinterpret_cast<void **>(&mapped));
    view = {buffer->GetGPUVirtualAddress(), size, sizeof(InstanceData)};
}
// 固定の形状頂点は初期化時だけ転送し、転送後はUnmapする。
void ParticleManager::CreateMeshBuffer(const std::span<const VertexData> &vertices,
                                       Microsoft::WRL::ComPtr<ID3D12Resource> &buffer, D3D12_VERTEX_BUFFER_VIEW &view) {
    const auto size = static_cast<UINT>(vertices.size_bytes());
    CreateUploadBuffer(size, buffer);
    VertexData *mapped = nullptr;
    buffer->Map(0, nullptr, reinterpret_cast<void **>(&mapped));
    std::memcpy(mapped, vertices.data(), size);
    buffer->Unmap(0, nullptr);
    view = {buffer->GetGPUVirtualAddress(), size, sizeof(VertexData)};
}

} // namespace Engine
