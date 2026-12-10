#pragma once
#include <memory>
#include "Object3dCommon.h"
#include "Model.h"
#include "MyMath.h"

namespace Engine {
// Constant buffer data bound to Object3d.VS.hlsl b0.
struct TransformationMatrix {
    Matrix4x4 wvp;
    Matrix4x4 world;
    Matrix4x4 lightViewProjection;
    Matrix4x4 worldInverseTranspose;
};

// Material constants bound to Object3d.PS.hlsl.
struct Material {
    Vector4 color;
    int32_t enableLighting;
    float shininess;
    float metallic;
    float emissive;
    Matrix4x4 uvTransform;
    float environmentCoefficient;
};

// Renderable 3D object instance.
// Object3d owns per-object transform/material buffers. Shared PSO and root
// signature state are owned by Object3dCommon.
class Object3d {
  public:
    // 生成と初期化を一組にし、未初期化の描画部品を呼出側へ渡さない。
    static std::unique_ptr<Object3d> Create(Object3dCommon *common, Model *model);

    // Creates constant buffers and writes default material values.
    void Initialize(Object3dCommon *object3dCommon);
    // 一括描画では個別のGPU定数バッファを作らず、CPU側の値だけを保持する。
    void InitializeForInstancing(Object3dCommon *object3dCommon);

    // Updates world, WVP, and light-view-projection matrices.
    void Update(const Matrix4x4 &lightVP);

    // Uses a caller-provided world matrix for joint-attached objects.
    void UpdateWithWorldMatrix(const Matrix4x4 &worldMatrix, const Matrix4x4 &lightVP);

    // Draws the assigned model with the current transform and material.
    void Draw();

    // Sets a non-owning model pointer. The caller must keep the model alive.
    void SetModel(Model *model) { model_ = model; }

    void SetPosition(const Vector3 &position) { transform_.translate = position; }
    void SetRotation(const Vector3 &rotation) { transform_.rotate = rotation; }
    void SetScale(const Vector3 &scale) { transform_.scale = scale; }

    // Draws depth for the shadow-map pass.
    void DrawShadow(const Matrix4x4 &lightViewProjection);

    // Sets the camera matrices used by the next Update().
    void SetCamera(const Matrix4x4 &view, const Matrix4x4 &projection) {
        viewMatrix_ = view;
        projectionMatrix_ = projection;
    }

    // 表示色を保持し、対応する材質データへ反映する。
    void SetColor(const Vector4 &color) {
        if (materialData_) {
            materialData_->color = color;
        }
    }
    // このモデルへ光源計算を適用するかを材質へ設定する。
    void SetEnableLighting(bool enable) {
        if (materialData_) {
            materialData_->enableLighting = (enable ? 1 : 0);
        }
    }
    // 鏡面反射の鋭さを材質へ設定する。
    void SetShininess(float shininess) {
        if (materialData_) {
            materialData_->shininess = shininess;
        }
    }
    // 金属反射の割合を材質へ設定する。
    void SetMetallic(float metallic) {
        if (materialData_) {
            materialData_->metallic = metallic;
        }
    }
    // 材質自身が発する光の強さを設定する。
    void SetEmissive(float emissive) {
        if (materialData_) {
            materialData_->emissive = emissive;
        }
    }
    // 環境反射の強さを、使用中の描画モデルへ反映する。
    void SetEnvironmentCoefficient(float coefficient) {
        if (materialData_) {
            materialData_->environmentCoefficient = coefficient;
        }
    }
    void SetUVTransform(const Transform &uvTransform);

    Model *GetModel() const { return model_; }
    const Transform &GetTransform() const { return transform_; }
    const Matrix4x4 &GetViewMatrix() const { return viewMatrix_; }
    const Matrix4x4 &GetProjectionMatrix() const { return projectionMatrix_; }
    const TransformationMatrix &GetUploadedTransform() const { return *transformationData_; }
    const Material &GetMaterial() const { return *materialData_; }
    const Vector3 &GetPosition() const { return transform_.translate; }

    ID3D12Resource *GetTransformationResource() const { return transformationResource_.Get(); }
    ID3D12Resource *GetMaterialResource() const { return materialResource_.Get(); }
    Object3dCommon *GetObject3dCommon() const { return object3dCommon_; }

  private:
    void InitializeValues(Object3dCommon *object3dCommon);
    Object3dCommon *object3dCommon_ = nullptr;
    Model *model_ = nullptr;

    Transform transform_ = {{1, 1, 1}, {0, 0, 0}, {0, 0, 0}};

    Matrix4x4 viewMatrix_{};
    Matrix4x4 projectionMatrix_{};

    // ComPtrがGPU資源を所有し、毎フレーム更新するMap先は資源の寿命内だけ借用する。
    Microsoft::WRL::ComPtr<ID3D12Resource> transformationResource_;
    TransformationMatrix *transformationData_ = nullptr;
    TransformationMatrix instanceTransform_{};

    Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
    Material *materialData_ = nullptr;
    Material instanceMaterial_{};
};

} // namespace Engine
