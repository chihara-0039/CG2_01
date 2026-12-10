#pragma once
#include <memory>
#include <wrl.h>
#include <d3d12.h>
#include "MyMath.h"
#include "SpriteCommon.h"

namespace Engine {
// 2D UIやHUD表示に使う矩形スプライト。
class Sprite {
  public:
    // 生成と初期化を一組にし、未初期化の描画部品を呼出側へ渡さない。
    static std::unique_ptr<Sprite> Create(SpriteCommon *common, uint32_t textureHandle);

    // 1頂点分の位置とUV。
    struct VertexData {
        Vector4 position;
        Vector2 texcoord;
    };

    // スプライト全体に乗算する色。
    struct Material {
        Vector4 color;
    };

    // 2D描画用のワールド・ビュー・プロジェクション合成行列。
    struct TransformationMatrix {
        Matrix4x4 wvp;
    };

  public:
    // 使用する共通描画設定とテクスチャを指定して初期化する。
    void Initialize(SpriteCommon *spriteCommon, uint32_t textureHandle);

    // 位置・サイズ・回転などの変更をGPUバッファへ反映する。
    void Update();

    // SpriteCommon::PreDraw後に呼び、現在のテクスチャで描画する。
    void Draw();

    // 画面上の表示位置を設定する。
    void SetPosition(const Vector2 &position) { position_ = position; }
    // Z軸回転角をラジアンで設定する。
    void SetRotation(float rotation) { rotation_ = rotation; }
    // 表示サイズをピクセル基準で設定する。
    void SetSize(const Vector2 &size) {
        if (size_.x != size.x || size_.y != size.y) {
            size_ = size;
            transferNeeded_ = true;
        }
    }
    void SetColor(const Vector4 &color) { materialData_->color = color; }

    // アンカーポイント。0.0～1.0で指定し、中心なら{0.5f, 0.5f}。
    void SetAnchorPoint(const Vector2 &anchor) {
        if (anchorPoint_.x != anchor.x || anchorPoint_.y != anchor.y) {
            anchorPoint_ = anchor;
            transferNeeded_ = true;
        }
    }

    // テクスチャの一部だけを表示するための切り抜き矩形をピクセル座標で指定する。
    void SetTextureRect(const Vector2 &position, const Vector2 &size);
    // 描画に使うテクスチャを差し替える。
    void SetTexture(uint32_t textureHandle);

    const Vector2 &GetPosition() const { return position_; }
    float GetRotation() const { return rotation_; }
    const Vector2 &GetSize() const { return size_; }

  private:
    // 頂点・色・WVP行列の専用領域を共有ページから確保する。
    void CreateBuffers();

    // サイズ、アンカー、切り抜き範囲をもとに頂点データを再計算する。
    void UpdateVertexData();

  private:
    SpriteCommon *spriteCommon_ = nullptr;
    uint32_t textureHandle_ = 0;

    // 2Dトランスフォーム情報。
    Vector2 position_ = {0.0f, 0.0f};
    float rotation_ = 0.0f;
    Vector2 size_ = {100.0f, 100.0f};
    Vector2 anchorPoint_ = {0.0f, 0.0f};

    // テクスチャ切り抜き情報。
    Vector2 textureLeftTop_ = {0.0f, 0.0f};
    Vector2 textureSize_ = {100.0f, 100.0f};

    // CPU側の変更をGPUへ再転送する必要があるか。
    bool transferNeeded_ = true; // 頂点データの再転送が必要か

    bool transformInitialized_ = false;
    Vector2 lastPosition_{};
    float lastRotation_ = 0.0f;

    // ComPtrがGPU資源を所有する。永続Mapの各ポインタは資源解放後に使用しない。
    Microsoft::WRL::ComPtr<ID3D12Resource> storageResource_;
    VertexData *vertexData_ = nullptr;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

    D3D12_GPU_VIRTUAL_ADDRESS materialAddress_ = 0;
    Material *materialData_ = nullptr;

    D3D12_GPU_VIRTUAL_ADDRESS transformationAddress_ = 0;
    TransformationMatrix *transformationMatrixData_ = nullptr;
};

} // namespace Engine
