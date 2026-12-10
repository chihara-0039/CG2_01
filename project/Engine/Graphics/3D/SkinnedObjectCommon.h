#pragma once
#include "DirectXCommon.h"
#include "TextureManager.h"
#include <d3d12.h>
#include <wrl.h>
#include "MyMath.h"

namespace Engine {
struct SkinnedPointLightData {
    Vector3 position;
    float intensity;
    Vector4 color;
    float radius;
    float padding[3];          // x: inner cone cosine
    Vector4 directionOuterCos; // xyz: emitted direction, w: outer cosine; -2 = point light
};

static_assert(sizeof(SkinnedPointLightData) == 64, "Light layout must match the HLSL 16-byte packing");

// スキニング描画用シェーダに渡すライト情報。
struct SkinnedDirectionalLight {
    Vector4 color;          // 平行光源の色
    Vector3 direction;      // 平行光源の向き
    float intensity;        // 平行光源の強さ
    Vector3 cameraPosition; // スペキュラ計算用のカメラ位置
    float paddingLight;     // 16 byte alignment padding
    SkinnedPointLightData pointLights[8];
    uint32_t pointLightCount;
    float pointLightPadding[3];
};

// 参照用の旧描画実装。現在のビルド対象には含めない。
// 現行のSkinnedObjectは、Object3dCommonとCompute Shaderによるスキニングを使う。
class SkinnedObjectCommon {
  public:
    // スキニング描画に必要な GPU リソースを作成する。
    void Initialize(DirectXCommon *dxCommon);

    // スキニング描画用 RootSignature / PSO / プリミティブ種別を CommandList に設定する。
    void PreDraw();

    DirectXCommon *GetDxCommon() const { return dxCommon_; }

    ID3D12RootSignature *GetRootSignature() const { return rootSignature_.Get(); }
    ID3D12PipelineState *GetPipelineState() const { return pipelineState_.Get(); }
    ID3D12PipelineState *GetShadowPipelineState() const { return shadowPipelineState_.Get(); }

    ID3D12RootSignature *GetInstancedRootSignature() const { return instancedRootSignature_.Get(); }
    ID3D12PipelineState *GetInstancedPipelineState() const { return instancedPipelineState_.Get(); }
    ID3D12PipelineState *GetInstancedShadowPipelineState() const { return instancedShadowPipelineState_.Get(); }
    ID3D12PipelineState *GetInstancedAlphaPipelineState() const { return instancedAlphaPipelineState_.Get(); }

    void SetDefaultLight();

    // 光源方向を描画用データへ反映する。
    void SetLightDirection(const Vector3 &direction) {
        if (lightData_) {
            lightData_->direction = Math::Normalize(direction);
        }
    }

    // 光源色を描画用データへ反映する。
    void SetLightColor(const Vector4 &color) {
        if (lightData_) {
            lightData_->color = color;
        }
    }

    // 光の強さを描画用データへ反映する。
    void SetLightIntensity(float intensity) {
        if (lightData_) {
            lightData_->intensity = intensity;
        }
    }

    // 視線方向の計算に使うカメラ位置を、シェーダー用データへ反映する。
    void SetCameraPosition(const Vector3 &cameraPosition) {
        if (lightData_) {
            lightData_->cameraPosition = cameraPosition;
        }
    }

    // このフレームへ登録した点光源を消し、次の登録に備える。
    void ClearPointLights() {
        if (lightData_) {
            lightData_->pointLightCount = 0;
        }
    }
    // 灯数の上限を確認し、位置と届く範囲を持つ点光源を追加する。
    bool AddPointLight(const Vector3 &pos, float intensity, const Vector4 &color, float radius = 10.0f) {
        if (!lightData_ || lightData_->pointLightCount >= 8) {
            return false;
        }
        SkinnedPointLightData &light = lightData_->pointLights[lightData_->pointLightCount++];
        light.position = pos;
        light.intensity = intensity;
        light.color = color;
        light.radius = radius > 0.01f ? radius : 0.01f;
        light.padding[0] = light.padding[1] = light.padding[2] = 0.0f;
        light.directionOuterCos = {0.0f, 0.0f, 0.0f, -2.0f};
        return true;
    }

    D3D12_GPU_VIRTUAL_ADDRESS GetLightGPUVirtualAddress() const { return lightResource_->GetGPUVirtualAddress(); }

    void SetTextureManager(TextureManager *textureManager) { textureManager_ = textureManager; }
    TextureManager *GetTextureManager() const { return textureManager_; }

    // 壁越しのプレイヤーシルエット表示用 PSO を CommandList に設定する。
    void PreDrawPlayerHighlight();

  private:
    void CreateRootSignature();
    void CreateGraphicsPipeline();
    void CreateLightBuffer();
    void CreateShadowPipeline();
    void CreateInstancedRootSignature();
    void CreateInstancedGraphicsPipeline();
    void CreateInstancedShadowPipeline();
    void CreatePlayerHighlightPipeline();
    void CreateInstancedAlphaPipeline();

  private:
    DirectXCommon *dxCommon_ = nullptr;
    TextureManager *textureManager_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;

    Microsoft::WRL::ComPtr<ID3D12Resource> lightResource_;
    SkinnedDirectionalLight *lightData_ = nullptr;

    Microsoft::WRL::ComPtr<ID3D12PipelineState> shadowPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> playerHighlightPipelineState_;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> instancedRootSignature_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> instancedPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> instancedShadowPipelineState_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> instancedAlphaPipelineState_;
};

} // namespace Engine
