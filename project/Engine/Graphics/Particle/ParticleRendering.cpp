#include "ParticleManager.h"
#include "HResult.h"
#include "MathConstants.h"
#include "GraphicsHelpers.h"
#include "ParticleRenderCatalog.h"
#include "ParticleBillboard.h"
#include "IParticleCollisionWorld.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <random>

namespace Engine {
using Microsoft::WRL::ComPtr;

namespace {
constexpr uint32_t kGPUParticleEmitCount = 10;
constexpr float kGPUParticleEmitFrequency = 0.5f;

enum class GPUParticleComputeRoot : uint32_t {
    ParticlesUAV = 0,
    FreeListIndexUAV,
    EmitterCBV,
    PerFrameCBV,
    FreeListUAV,
    Count
};

constexpr uint32_t ToRootIndex(GPUParticleComputeRoot root) {
    return static_cast<uint32_t>(root);
}

// 指定サイズのGPUバッファを作成し、利用可能な状態で返す。
ComPtr<ID3D12Resource> CreateBufferResource(ID3D12Device *device, D3D12_HEAP_TYPE heapType, UINT64 byteSize,
                                            D3D12_RESOURCE_STATES initialState,
                                            D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {

    auto heapProps = GraphicsHelpers::HeapProperties(heapType);
    auto desc = GraphicsHelpers::BufferDescription(byteSize, flags);

    ComPtr<ID3D12Resource> resource;
    HRESULT hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc, initialState, nullptr,
                                                 IID_PPV_ARGS(&resource));
    Engine::CheckHResult(hr, __func__);
    return resource;
}
}

// 描画順を整え、形状別のインスタンスバッファへ転送する。
void ParticleManager::BuildInstanceData(const Matrix4x4 &viewMatrix, const Matrix4x4 &projectionMatrix) {
    // 2. データ書き込み
    planeInstanceCount_ = 0;
    cloudInstanceCount_ = 0;
    ringInstanceCount_ = 0;
    cylinderInstanceCount_ = 0;
    const Matrix4x4 viewProjection = Math::Multiply(viewMatrix, projectionMatrix);
    Matrix4x4 cameraMatrix = Math::Inverse(viewMatrix);
    Matrix4x4 billboardMat = Math::MakeIdentity4x4();
    billboardMat.m[0][0] = cameraMatrix.m[0][0];
    billboardMat.m[0][1] = cameraMatrix.m[0][1];
    billboardMat.m[0][2] = cameraMatrix.m[0][2];
    billboardMat.m[1][0] = cameraMatrix.m[1][0];
    billboardMat.m[1][1] = cameraMatrix.m[1][1];
    billboardMat.m[1][2] = cameraMatrix.m[1][2];
    billboardMat.m[2][0] = cameraMatrix.m[2][0];
    billboardMat.m[2][1] = cameraMatrix.m[2][1];
    billboardMat.m[2][2] = cameraMatrix.m[2][2];

    if (perViewData_) {
        perViewData_->viewProjection = viewProjection;
        perViewData_->billboardMatrix = billboardMat;
    }

    for (auto &[groupName, group] : particleGroups_) {
        (void)groupName;
        group.planeInstanceStart = planeInstanceCount_;
        group.cloudInstanceStart = cloudInstanceCount_;
        group.ringInstanceStart = ringInstanceCount_;
        group.cylinderInstanceStart = cylinderInstanceCount_;
        group.planeInstanceCount = 0;
        group.cloudInstanceCount = 0;
        group.ringInstanceCount = 0;
        group.cylinderInstanceCount = 0;

        // グループごとの出力先を束ね、粒子の描画方式だけで参照先を選ぶ。
        struct Batch {
            uint32_t *count;
            uint32_t *groupCount;
            InstanceData *data;
        };
        const std::array<Batch, 4> batches{
            {{&planeInstanceCount_, &group.planeInstanceCount, instancingDataMapped_},
             {&cloudInstanceCount_, &group.cloudInstanceCount, cloudInstancingDataMapped_},
             {&ringInstanceCount_, &group.ringInstanceCount, ringInstancingDataMapped_},
             {&cylinderInstanceCount_, &group.cylinderInstanceCount, cylinderInstancingDataMapped_}}};
        // 透過粒子は奥から描く。作業領域を再利用し、奥行きの再計算も避ける。
        drawOrder_.Build(group.particles, viewMatrix);
        for (const auto &entry : drawOrder_.Entries()) {
            const Particle &particle = *entry.particle;
            const auto kind = ParticleRendering::Get(particle.type, particle.shape);
            const auto &batch = batches[static_cast<size_t>(kind)];
            uint32_t *indexPtr = batch.count;
            uint32_t *groupCountPtr = batch.groupCount;
            InstanceData *instancingData = batch.data;
            const bool useBillboard = !particle.worldAligned && kind != ParticleRendering::Batch::Cylinder;

            uint32_t &index = *indexPtr;

            if (index >= kMaxParticles) {
                continue;
            }

            float rotation = particle.transform.rotate.z;
            Matrix4x4 particleBillboard = billboardMat;
            if (particle.velocityAligned || particle.type == Particle::Type::StormRain) {
                particleBillboard = ParticleBillboard::AlongVelocity(
                    particle.velocity, particle.transform.translate,
                    {cameraMatrix.m[3][0], cameraMatrix.m[3][1], cameraMatrix.m[3][2]});
                rotation = 0;
            }
            Matrix4x4 worldMat = useBillboard
                                     ? ParticleBillboard::World(particle.transform.scale, rotation, particleBillboard,
                                                                particle.transform.translate)
                                     : Math::MakeAffineMatrix(particle.transform.scale, particle.transform.rotate,
                                                              particle.transform.translate);
            Matrix4x4 wvp = Math::Multiply(worldMat, viewProjection);

            instancingData[index].wvp = wvp;
            instancingData[index].color = particle.color;
            if (particle.ambientCloud) {
                // 発生済みの雲も現在時刻の空色・光源に追従させる。
                instancingData[index].color.x = ambientCloudEmitter_.color.x;
                instancingData[index].color.y = ambientCloudEmitter_.color.y;
                instancingData[index].color.z = ambientCloudEmitter_.color.z;
            }
            if (particle.type == Particle::Type::StormCloud) {
                const Vector3 &direction = ambientCloudEmitter_.lightDirection;
                instancingData[index].lightColor = {
                    ambientCloudEmitter_.lightColor.x * ambientCloudEmitter_.lightIntensity,
                    ambientCloudEmitter_.lightColor.y * ambientCloudEmitter_.lightIntensity,
                    ambientCloudEmitter_.lightColor.z * ambientCloudEmitter_.lightIntensity, 1.0f};
                // 光源方向をビルボードの座標系へ変換。カメラや雲の回転にも追従する。
                const float viewX = direction.x * viewMatrix.m[0][0] + direction.y * viewMatrix.m[1][0] +
                                    direction.z * viewMatrix.m[2][0];
                const float viewY = direction.x * viewMatrix.m[0][1] + direction.y * viewMatrix.m[1][1] +
                                    direction.z * viewMatrix.m[2][1];
                const float cosRotation = std::cos(particle.transform.rotate.z);
                const float sinRotation = std::sin(particle.transform.rotate.z);
                instancingData[index].lightDirection = {viewX * cosRotation + viewY * sinRotation,
                                                        -viewX * sinRotation + viewY * cosRotation};
                instancingData[index].ambientLight = ambientCloudEmitter_.ambientLight;
            } else {
                instancingData[index].lightColor = {1.0f, 1.0f, 1.0f, 1.0f};
                instancingData[index].lightDirection = {0.0f, -1.0f};
                instancingData[index].ambientLight = 1.0f;
            }
            instancingData[index].shape = particle.shape != ParticleShape::kCircle      ? particle.shape
                                          : particle.type == Particle::Type::StormCloud ? ParticleShape::kCloud
                                          : particle.type == Particle::Type::Lightning  ? ParticleShape::kStreak
                                                                                        : ParticleShape::kCircle;
            index++;
            (*groupCountPtr)++;
        }
    }
}

// 粒子の発生・更新・描画の表示対象を選び、描画コマンドを記録する。
void ParticleManager::Draw() {
    if (planeInstanceCount_ == 0 && cloudInstanceCount_ == 0 && ringInstanceCount_ == 0 &&
        cylinderInstanceCount_ == 0) {
        if (drawGPUParticleSphere_) {
            DrawGPUParticles();
        }
        return;
    }

    auto commandList = dxCommon_->GetCommandList();

    // ★ここがNULLだと落ちる。CreatePipelineStateが失敗しているとここでエラーになる
    assert(pipelineState_ != nullptr && "PipelineState not created!");

    commandList->SetPipelineState(pipelineState_.Get());
    commandList->SetGraphicsRootSignature(rootSignature_.Get());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    for (const auto &[groupName, group] : particleGroups_) {
        (void)groupName;
        const uint32_t groupInstanceCount =
            group.planeInstanceCount + group.cloudInstanceCount + group.ringInstanceCount + group.cylinderInstanceCount;
        if (groupInstanceCount == 0) {
            continue;
        }

        const uint32_t textureHandle = group.textureHandle != 0 ? group.textureHandle : textureHandle_;
        auto srvHandle = textureManager_->GetSrvHandleGPU(textureHandle);
        commandList->SetGraphicsRootDescriptorTable(0, srvHandle);

        if (group.cloudInstanceCount > 0) {
            commandList->SetPipelineState(cloudPipelineState_.Get());
            commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
            commandList->IASetVertexBuffers(1, 1, &cloudInstancingBufferView_);
            commandList->DrawInstanced(planeVertexCount_, group.cloudInstanceCount, 0, group.cloudInstanceStart);
        }

        if (group.planeInstanceCount > 0) {
            commandList->SetPipelineState(pipelineState_.Get());
            commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
            commandList->IASetVertexBuffers(1, 1, &instancingBufferView_);
            commandList->DrawInstanced(planeVertexCount_, group.planeInstanceCount, 0, group.planeInstanceStart);
        }

        if (group.ringInstanceCount > 0) {
            commandList->SetPipelineState(primitivePipelineState_.Get());
            commandList->IASetVertexBuffers(0, 1, &ringVertexBufferView_);
            commandList->IASetVertexBuffers(1, 1, &ringInstancingBufferView_);
            commandList->DrawInstanced(ringVertexCount_, group.ringInstanceCount, 0, group.ringInstanceStart);
        }

        if (group.cylinderInstanceCount > 0) {
            commandList->SetPipelineState(primitivePipelineState_.Get());
            commandList->IASetVertexBuffers(0, 1, &cylinderVertexBufferView_);
            commandList->IASetVertexBuffers(1, 1, &cylinderInstancingBufferView_);
            commandList->DrawInstanced(cylinderVertexCount_, group.cylinderInstanceCount, 0,
                                       group.cylinderInstanceStart);
        }
    }

    if (drawGPUParticleSphere_) {
        DrawGPUParticles();
    }
}

// シェーダーへ渡す定数・テクスチャの配置を定義する。
void ParticleManager::CreateRootSignature() {
    D3D12_DESCRIPTOR_RANGE range = {};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;

    D3D12_ROOT_PARAMETER rootParams[3] = {};
    rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rootParams[0].DescriptorTable.NumDescriptorRanges = 1;
    rootParams[0].DescriptorTable.pDescriptorRanges = &range;
    rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    rootParams[1].Descriptor.ShaderRegister = 0;
    rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

    rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParams[2].Descriptor.ShaderRegister = 0;
    rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

    D3D12_STATIC_SAMPLER_DESC sampler = {};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

    D3D12_ROOT_SIGNATURE_DESC desc = {};
    desc.NumParameters = _countof(rootParams);
    desc.pParameters = rootParams;
    desc.NumStaticSamplers = 1;
    desc.pStaticSamplers = &sampler;
    desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ComPtr<ID3DBlob> blob, errorBlob;
    HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errorBlob);
    assert(SUCCEEDED(hr));
    hr = dxCommon_->GetDevice()->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                     IID_PPV_ARGS(&rootSignature_));
    assert(SUCCEEDED(hr));
}

// シェーダーと合成方法をまとめた描画パイプラインを作成する。
void ParticleManager::CreatePipelineState() {
    // --- ★修正ポイント: InputLayoutをHLSLと完全に一致させる ---
    D3D12_INPUT_ELEMENT_DESC inputLayout[] = {
        // Slot 0: メッシュデータ
        {"POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},

        // Slot 1: インスタンスデータ (WVP行列を4つのfloat4に分割して定義)
        // HLSL側: INSTANCE_WVP0, 1, 2, 3 に対応
        {"INSTANCE_WVP", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"INSTANCE_WVP", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 16, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"INSTANCE_WVP", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 32, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"INSTANCE_WVP", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 48, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},

        // Color
        {"INSTANCE_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 64, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"INSTANCE_LIGHT_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 80, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,
         1},
        {"INSTANCE_LIGHT_DIRECTION", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 96, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA,
         1},
        {"INSTANCE_AMBIENT_LIGHT", 0, DXGI_FORMAT_R32_FLOAT, 1, 104, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
        {"INSTANCE_SHAPE", 0, DXGI_FORMAT_R32_FLOAT, 1, 108, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1},
    };

    // シェーダーコンパイル (パスにhlsl/を追加済み)
    auto vsBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/Particle.VS.hlsl", L"vs_6_0");
    auto psBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/Particle.PS.hlsl", L"ps_6_0");
    auto primitivePsBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/ParticlePrimitive.PS.hlsl", L"ps_6_0");
    assert(vsBlob != nullptr && "VS Compile Failed");
    assert(psBlob != nullptr && "PS Compile Failed");
    assert(primitivePsBlob != nullptr && "Primitive PS Compile Failed");

    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    GraphicsHelpers::SetMeshShaders(psoDesc, rootSignature_.Get(), {inputLayout, _countof(inputLayout)}, vsBlob.Get(),
                                    psBlob.Get());

    // ブレンド設定 (加算合成)
    auto &blend = psoDesc.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    blend.DestBlend = D3D12_BLEND_ONE;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ONE;
    blend.DestBlendAlpha = D3D12_BLEND_ZERO;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;

    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    psoDesc.DepthStencilState.DepthEnable = TRUE;
    psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.SampleDesc.Count = 1;

    // ★重要: ここで失敗すると pipelineState_ がNULLになり、描画時に落ちる
    HRESULT hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pipelineState_));
    if (FAILED(hr)) {
        OutputDebugStringA("Failed to create GraphicsPipelineState for Particles!\n");
        assert(false);
    }

    // 黒雲は加算合成だと黒が消えるため、通常のアルファ合成で別描画する。
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.SrcBlendAlpha = D3D12_BLEND_ONE;
    blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
    hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&cloudPipelineState_));
    if (FAILED(hr)) {
        OutputDebugStringA("Failed to create GraphicsPipelineState for Storm Clouds!\n");
        assert(false);
    }

    // リング・柱・通常パーティクルは従来どおり加算合成。
    blend.DestBlend = D3D12_BLEND_ONE;
    blend.DestBlendAlpha = D3D12_BLEND_ZERO;

    psoDesc.PS = {primitivePsBlob->GetBufferPointer(), primitivePsBlob->GetBufferSize()};
    hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&primitivePipelineState_));
    if (FAILED(hr)) {
        OutputDebugStringA("Failed to create GraphicsPipelineState for Particle Primitives!\n");
        assert(false);
    }

    auto gpuVsBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/GPUParticle.VS.hlsl", L"vs_6_0");
    assert(gpuVsBlob != nullptr && "GPU Particle VS Compile Failed");
    psoDesc.InputLayout = {inputLayout, 3};
    psoDesc.VS = {gpuVsBlob->GetBufferPointer(), gpuVsBlob->GetBufferSize()};
    psoDesc.PS = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};

    hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&gpuParticlePipelineState_));
    if (FAILED(hr)) {
        OutputDebugStringA("Failed to create GraphicsPipelineState for GPU Particles!\n");
        assert(false);
    }
}

// GPUパーティクルの状態・空き番号・描画定数を保持するバッファを作成する。
void ParticleManager::CreateGPUParticleResources() {
    auto device = dxCommon_->GetDevice();

    gpuParticleResource_ =
        CreateBufferResource(device, D3D12_HEAP_TYPE_DEFAULT, sizeof(GPUParticle) * kMaxGPUParticles,
                             D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    gpuParticleResourceState_ = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

    gpuParticleFreeListIndexResource_ =
        CreateBufferResource(device, D3D12_HEAP_TYPE_DEFAULT, sizeof(int32_t), D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                             D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

    gpuParticleFreeListResource_ =
        CreateBufferResource(device, D3D12_HEAP_TYPE_DEFAULT, sizeof(uint32_t) * kMaxGPUParticles,
                             D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

    perViewResource_ =
        CreateBufferResource(device, D3D12_HEAP_TYPE_UPLOAD, GraphicsHelpers::ConstantBufferSize(sizeof(PerView)),
                             D3D12_RESOURCE_STATE_GENERIC_READ);
    perViewResource_->Map(0, nullptr, reinterpret_cast<void **>(&perViewData_));
    perViewData_->viewProjection = Math::MakeIdentity4x4();
    perViewData_->billboardMatrix = Math::MakeIdentity4x4();

    gpuParticleEmitterResource_ = CreateBufferResource(
        device, D3D12_HEAP_TYPE_UPLOAD, GraphicsHelpers::ConstantBufferSize(sizeof(GPUParticleEmitterSphere)),
        D3D12_RESOURCE_STATE_GENERIC_READ);
    gpuParticleEmitterResource_->Map(0, nullptr, reinterpret_cast<void **>(&gpuParticleEmitterData_));
    gpuParticleEmitter_.translate = {0.0f, 0.0f, 0.0f};
    gpuParticleEmitter_.radius = 1.0f;
    gpuParticleEmitter_.count = kGPUParticleEmitCount;
    gpuParticleEmitter_.frequency = kGPUParticleEmitFrequency;
    *gpuParticleEmitterData_ = gpuParticleEmitter_;

    gpuParticlePerFrameResource_ = CreateBufferResource(
        device, D3D12_HEAP_TYPE_UPLOAD, GraphicsHelpers::ConstantBufferSize(sizeof(GPUParticlePerFrame)),
        D3D12_RESOURCE_STATE_GENERIC_READ);
    gpuParticlePerFrameResource_->Map(0, nullptr, reinterpret_cast<void **>(&gpuParticlePerFrameData_));
    *gpuParticlePerFrameData_ = gpuParticlePerFrame_;
}

// GPUパーティクルの初期化・発生・更新・描画設定を作成する。
void ParticleManager::CreateGPUParticlePipeline() {
    D3D12_ROOT_PARAMETER rootParams[ToRootIndex(GPUParticleComputeRoot::Count)] = {};

    auto setRootDescriptor = [&](GPUParticleComputeRoot root, D3D12_ROOT_PARAMETER_TYPE type, UINT shaderRegister) {
        D3D12_ROOT_PARAMETER &param = rootParams[ToRootIndex(root)];
        param.ParameterType = type;
        param.Descriptor.ShaderRegister = shaderRegister;
        param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    };

    setRootDescriptor(GPUParticleComputeRoot::ParticlesUAV, D3D12_ROOT_PARAMETER_TYPE_UAV, 0);
    setRootDescriptor(GPUParticleComputeRoot::FreeListIndexUAV, D3D12_ROOT_PARAMETER_TYPE_UAV, 1);
    setRootDescriptor(GPUParticleComputeRoot::EmitterCBV, D3D12_ROOT_PARAMETER_TYPE_CBV, 0);
    setRootDescriptor(GPUParticleComputeRoot::PerFrameCBV, D3D12_ROOT_PARAMETER_TYPE_CBV, 1);
    setRootDescriptor(GPUParticleComputeRoot::FreeListUAV, D3D12_ROOT_PARAMETER_TYPE_UAV, 2);

    D3D12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
    rootSignatureDesc.NumParameters = _countof(rootParams);
    rootSignatureDesc.pParameters = rootParams;

    ComPtr<ID3DBlob> blob, errorBlob;
    HRESULT hr = D3D12SerializeRootSignature(&rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errorBlob);
    if (FAILED(hr)) {
        if (errorBlob) {
            OutputDebugStringA(static_cast<const char *>(errorBlob->GetBufferPointer()));
        }
        assert(false);
    }

    hr = dxCommon_->GetDevice()->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(),
                                                     IID_PPV_ARGS(&initializeParticleRootSignature_));
    assert(SUCCEEDED(hr));

    auto csBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/InitializeParticle.CS.hlsl", L"cs_6_0");
    assert(csBlob != nullptr && "InitializeParticle CS Compile Failed");

    D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.pRootSignature = initializeParticleRootSignature_.Get();
    psoDesc.CS = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};
    hr = dxCommon_->GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&initializeParticlePipelineState_));
    assert(SUCCEEDED(hr));

    auto emitCsBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/EmitParticle.CS.hlsl", L"cs_6_0");
    assert(emitCsBlob != nullptr && "EmitParticle CS Compile Failed");

    psoDesc.CS = {emitCsBlob->GetBufferPointer(), emitCsBlob->GetBufferSize()};
    hr = dxCommon_->GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&emitParticlePipelineState_));
    assert(SUCCEEDED(hr));

    auto updateCsBlob = dxCommon_->CompileShader(L"Resources/shaders/hlsl/UpdateParticle.CS.hlsl", L"cs_6_0");
    assert(updateCsBlob != nullptr && "UpdateParticle CS Compile Failed");

    psoDesc.CS = {updateCsBlob->GetBufferPointer(), updateCsBlob->GetBufferSize()};
    hr = dxCommon_->GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&updateParticlePipelineState_));
    assert(SUCCEEDED(hr));
}

// パーティクル状態と空きリストを初期値へそろえる。
void ParticleManager::InitializeGPUParticles() {
    if (gpuParticlesInitialized_ || !gpuParticleResource_ || !initializeParticleRootSignature_ ||
        !initializeParticlePipelineState_) {
        return;
    }

    auto commandList = dxCommon_->GetCommandList();
    TransitionGPUParticleResource(D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    commandList->SetComputeRootSignature(initializeParticleRootSignature_.Get());
    commandList->SetPipelineState(initializeParticlePipelineState_.Get());
    commandList->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::ParticlesUAV),
                                                   gpuParticleResource_->GetGPUVirtualAddress());
    commandList->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::FreeListIndexUAV),
                                                   gpuParticleFreeListIndexResource_->GetGPUVirtualAddress());
    commandList->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::FreeListUAV),
                                                   gpuParticleFreeListResource_->GetGPUVirtualAddress());
    commandList->Dispatch(1, 1, 1);
    TransitionGPUParticleResource(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    gpuParticlesInitialized_ = true;
}

// 発生条件をGPUへ渡し、空きスロットへ新しい粒子を作る。
void ParticleManager::EmitGPUParticles() {
    if (!gpuParticlesInitialized_ || !emitParticlePipelineState_ || !gpuParticleResource_ ||
        !gpuParticleFreeListIndexResource_ || !gpuParticleFreeListResource_ || !gpuParticleEmitterResource_ ||
        !gpuParticlePerFrameResource_) {
        return;
    }

    if (gpuParticleEmitterData_) {
        *gpuParticleEmitterData_ = gpuParticleEmitter_;
    }
    if (gpuParticlePerFrameData_) {
        *gpuParticlePerFrameData_ = gpuParticlePerFrame_;
    }

    if (gpuParticleEmitter_.emit == 0) {
        return;
    }

    auto commandList = dxCommon_->GetCommandList();
    BindParticleCompute(commandList, emitParticlePipelineState_.Get());
    commandList->Dispatch(1, 1, 1);

    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource = gpuParticleResource_.Get();
    commandList->ResourceBarrier(1, &barrier);
}

// GPU上の粒子に速度・寿命などの時間変化を適用する。
void ParticleManager::UpdateGPUParticles() {
    if (!gpuParticlesInitialized_ || !updateParticlePipelineState_ || !gpuParticleResource_ ||
        !gpuParticleFreeListIndexResource_ || !gpuParticleFreeListResource_ || !gpuParticleEmitterResource_ ||
        !gpuParticlePerFrameResource_) {
        return;
    }

    if (gpuParticlePerFrameData_) {
        *gpuParticlePerFrameData_ = gpuParticlePerFrame_;
    }

    auto commandList = dxCommon_->GetCommandList();
    BindParticleCompute(commandList, updateParticlePipelineState_.Get());
    commandList->Dispatch(1, 1, 1);
}

// GPUで更新した粒子の状態を使い、まとめて描画する。
void ParticleManager::DrawGPUParticles() {
    if (!gpuParticlePipelineState_ || !gpuParticleResource_ || !perViewResource_) {
        return;
    }

    InitializeGPUParticles();
    EmitGPUParticles();
    UpdateGPUParticles();

    auto commandList = dxCommon_->GetCommandList();
    TransitionGPUParticleResource(D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

    commandList->SetPipelineState(gpuParticlePipelineState_.Get());
    commandList->SetGraphicsRootSignature(rootSignature_.Get());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    commandList->SetGraphicsRootDescriptorTable(0, textureManager_->GetSrvHandleGPU(textureHandle_));
    commandList->SetGraphicsRootShaderResourceView(1, gpuParticleResource_->GetGPUVirtualAddress());
    commandList->SetGraphicsRootConstantBufferView(2, perViewResource_->GetGPUVirtualAddress());
    commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
    commandList->DrawInstanced(planeVertexCount_, kMaxGPUParticles, 0, 0);
}

// GPUパーティクル用リソースを、計算または参照に必要な状態へ切り替える。
void ParticleManager::TransitionGPUParticleResource(D3D12_RESOURCE_STATES stateAfter) {
    if (!gpuParticleResource_ || gpuParticleResourceState_ == stateAfter) {
        return;
    }

    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = gpuParticleResource_.Get();
    barrier.Transition.StateBefore = gpuParticleResourceState_;
    barrier.Transition.StateAfter = stateAfter;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    dxCommon_->GetCommandList()->ResourceBarrier(1, &barrier);
    gpuParticleResourceState_ = stateAfter;
}

// パーティクル描画に使う基本形状の頂点を作成する。
void ParticleManager::CreateMesh() {
    VertexData vertices[] = {
        {{-0.5f, 0.5f, 0, 1}, {0.0f, 0.0f}, {0, 0, -1}},  {{0.5f, 0.5f, 0, 1}, {1.0f, 0.0f}, {0, 0, -1}},
        {{-0.5f, -0.5f, 0, 1}, {0.0f, 1.0f}, {0, 0, -1}}, {{-0.5f, -0.5f, 0, 1}, {0.0f, 1.0f}, {0, 0, -1}},
        {{0.5f, 0.5f, 0, 1}, {1.0f, 0.0f}, {0, 0, -1}},   {{0.5f, -0.5f, 0, 1}, {1.0f, 1.0f}, {0, 0, -1}},
    };

    planeVertexCount_ = static_cast<uint32_t>(_countof(vertices));
    CreateMeshBuffer(vertices, vertexBuffer_, vertexBufferView_);
}

// リング状のパーティクル形状を頂点列へ展開する。
void ParticleManager::CreateRingMesh() {
    constexpr uint32_t kRingDivide = 64;
    constexpr float kOuterRadius = 0.5f;
    constexpr float kInnerRadius = 0.34f;
    constexpr float kPi = Math::kPi;

    std::vector<VertexData> vertices;
    vertices.reserve(kRingDivide * 6);

    for (uint32_t index = 0; index < kRingDivide; ++index) {
        float t0 = static_cast<float>(index) / static_cast<float>(kRingDivide);
        float t1 = static_cast<float>(index + 1) / static_cast<float>(kRingDivide);
        float angle0 = t0 * 2.0f * kPi;
        float angle1 = t1 * 2.0f * kPi;

        float sin0 = std::sin(angle0);
        float cos0 = std::cos(angle0);
        float sin1 = std::sin(angle1);
        float cos1 = std::cos(angle1);

        VertexData outer0 = {{sin0 * kOuterRadius, cos0 * kOuterRadius, 0.0f, 1.0f}, {0.5f, 0.5f}, {0, 0, -1}};
        VertexData outer1 = {{sin1 * kOuterRadius, cos1 * kOuterRadius, 0.0f, 1.0f}, {0.5f, 0.5f}, {0, 0, -1}};
        VertexData inner0 = {{sin0 * kInnerRadius, cos0 * kInnerRadius, 0.0f, 1.0f}, {0.5f, 0.5f}, {0, 0, -1}};
        VertexData inner1 = {{sin1 * kInnerRadius, cos1 * kInnerRadius, 0.0f, 1.0f}, {0.5f, 0.5f}, {0, 0, -1}};

        vertices.push_back(outer0);
        vertices.push_back(outer1);
        vertices.push_back(inner0);
        vertices.push_back(inner0);
        vertices.push_back(outer1);
        vertices.push_back(inner1);
    }

    ringVertexCount_ = static_cast<uint32_t>(vertices.size());
    CreateMeshBuffer(vertices, ringVertexBuffer_, ringVertexBufferView_);
}

// 円柱状のパーティクル形状を頂点列へ展開する。
void ParticleManager::CreateCylinderMesh() {
    constexpr uint32_t kCylinderDivide = 64;
    constexpr float kTopRadius = 0.5f;
    constexpr float kBottomRadius = 0.5f;
    constexpr float kHeight = 1.0f;
    constexpr float kPi = Math::kPi;

    std::vector<VertexData> vertices;
    vertices.reserve(kCylinderDivide * 6);

    for (uint32_t index = 0; index < kCylinderDivide; ++index) {
        float t0 = static_cast<float>(index) / static_cast<float>(kCylinderDivide);
        float t1 = static_cast<float>(index + 1) / static_cast<float>(kCylinderDivide);
        float angle0 = t0 * 2.0f * kPi;
        float angle1 = t1 * 2.0f * kPi;

        float sin0 = std::sin(angle0);
        float cos0 = std::cos(angle0);
        float sin1 = std::sin(angle1);
        float cos1 = std::cos(angle1);

        VertexData top0 = {{sin0 * kTopRadius, kHeight, cos0 * kTopRadius, 1.0f}, {t0, 0.0f}, {sin0, 0, cos0}};
        VertexData top1 = {{sin1 * kTopRadius, kHeight, cos1 * kTopRadius, 1.0f}, {t1, 0.0f}, {sin1, 0, cos1}};
        VertexData bottom0 = {{sin0 * kBottomRadius, 0.0f, cos0 * kBottomRadius, 1.0f}, {t0, 1.0f}, {sin0, 0, cos0}};
        VertexData bottom1 = {{sin1 * kBottomRadius, 0.0f, cos1 * kBottomRadius, 1.0f}, {t1, 1.0f}, {sin1, 0, cos1}};

        vertices.push_back(top0);
        vertices.push_back(top1);
        vertices.push_back(bottom0);
        vertices.push_back(bottom0);
        vertices.push_back(top1);
        vertices.push_back(bottom1);
    }

    cylinderVertexCount_ = static_cast<uint32_t>(vertices.size());
    CreateMeshBuffer(vertices, cylinderVertexBuffer_, cylinderVertexBufferView_);
}

// 発生・更新カーネルが共有する、粒子・空きリスト・定数の接続。
void ParticleManager::BindParticleCompute(ID3D12GraphicsCommandList *commands, ID3D12PipelineState *pipeline) {
    TransitionGPUParticleResource(D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    commands->SetComputeRootSignature(initializeParticleRootSignature_.Get());
    commands->SetPipelineState(pipeline);
    commands->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::ParticlesUAV),
                                                gpuParticleResource_->GetGPUVirtualAddress());
    commands->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::FreeListIndexUAV),
                                                gpuParticleFreeListIndexResource_->GetGPUVirtualAddress());
    commands->SetComputeRootConstantBufferView(ToRootIndex(GPUParticleComputeRoot::EmitterCBV),
                                               gpuParticleEmitterResource_->GetGPUVirtualAddress());
    commands->SetComputeRootConstantBufferView(ToRootIndex(GPUParticleComputeRoot::PerFrameCBV),
                                               gpuParticlePerFrameResource_->GetGPUVirtualAddress());
    commands->SetComputeRootUnorderedAccessView(ToRootIndex(GPUParticleComputeRoot::FreeListUAV),
                                                gpuParticleFreeListResource_->GetGPUVirtualAddress());
}

} // namespace Engine
