#pragma once
#include "../Engine/Graphics/GraphicsHelpers.h"
#include "../Engine/Graphics/GraphicsLayouts.h"
#include "../Game/Collision/StageCellBounds.h"
#include <cassert>
#include <iostream>

// 共通化後もバッファ・描画設定・衝突境界の規則が変わらないことを確認する。
inline void VerifyFunctionReuse() {
    const auto upload = Engine::GraphicsHelpers::HeapProperties(D3D12_HEAP_TYPE_UPLOAD);
    const auto gpu = Engine::GraphicsHelpers::HeapProperties(D3D12_HEAP_TYPE_DEFAULT);
    assert(upload.Type == D3D12_HEAP_TYPE_UPLOAD && gpu.Type == D3D12_HEAP_TYPE_DEFAULT);
    assert(upload.CreationNodeMask == 1 && upload.VisibleNodeMask == 1);
    const auto buffer = Engine::GraphicsHelpers::BufferDescription(4096, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    assert(buffer.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER && buffer.Width == 4096);
    assert(buffer.Layout == D3D12_TEXTURE_LAYOUT_ROW_MAJOR && buffer.SampleDesc.Count == 1);
    assert(buffer.Height == 1 && buffer.DepthOrArraySize == 1 && buffer.MipLevels == 1);
    assert(buffer.Flags == D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS && buffer.Format == DXGI_FORMAT_UNKNOWN);
    assert(Engine::GraphicsHelpers::ConstantBufferSize(1) == 256 &&
           Engine::GraphicsHelpers::ConstantBufferSize(256) == 256);
    assert(Engine::GraphicsHelpers::ConstantBufferSize(257) == 512 &&
           Engine::GraphicsHelpers::ConstantBufferSize(0x100000001ull) == 0x100000100ull);
    const auto transition = Engine::GraphicsHelpers::TransitionBarrier(nullptr, D3D12_RESOURCE_STATE_COPY_DEST,
                                                                       D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    assert(transition.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION &&
           transition.Flags == D3D12_RESOURCE_BARRIER_FLAG_NONE);
    assert(transition.Transition.StateBefore == D3D12_RESOURCE_STATE_COPY_DEST);
    assert(transition.Transition.StateAfter == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    assert(transition.Transition.Subresource == D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);

    // 深度と合成は別の責務。深度を変えてもアルファ合成の設定を書き換えない。
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline{};
    pipeline.BlendState.RenderTarget[0].BlendEnable = TRUE;
    Engine::GraphicsHelpers::SetDepth(pipeline, FALSE, D3D12_DEPTH_WRITE_MASK_ZERO, D3D12_COMPARISON_FUNC_ALWAYS,
                                      DXGI_FORMAT_D24_UNORM_S8_UINT);
    Engine::GraphicsHelpers::SetSolidRasterizer(pipeline, D3D12_CULL_MODE_BACK);
    Engine::GraphicsHelpers::SetTriangleTarget(pipeline, DXGI_FORMAT_R8G8B8A8_UNORM);
    assert(!pipeline.DepthStencilState.DepthEnable &&
           pipeline.DepthStencilState.DepthWriteMask == D3D12_DEPTH_WRITE_MASK_ZERO);
    assert(pipeline.DepthStencilState.DepthFunc == D3D12_COMPARISON_FUNC_ALWAYS);
    assert(pipeline.BlendState.RenderTarget[0].BlendEnable);
    assert(pipeline.RasterizerState.CullMode == D3D12_CULL_MODE_BACK && pipeline.RasterizerState.FrontCounterClockwise);
    assert(pipeline.NumRenderTargets == 1 && pipeline.SampleDesc.Count == 1 &&
           pipeline.SampleMask == D3D12_DEFAULT_SAMPLE_MASK);
    const auto colored = Engine::GraphicsLayouts::ColoredMesh(), skinned = Engine::GraphicsLayouts::SkinnedMesh();
    assert(colored.NumElements == 4 && colored.pInputElementDescs[3].AlignedByteOffset == 36);
    assert(skinned.NumElements == 6 && skinned.pInputElementDescs[4].Format == DXGI_FORMAT_R32G32B32A32_SINT);
    assert(skinned.pInputElementDescs[5].AlignedByteOffset == D3D12_APPEND_ALIGNED_ELEMENT);
    assert(Engine::GraphicsLayouts::PositionOnly().NumElements == 1 &&
           Engine::GraphicsLayouts::SurfaceMesh().NumElements == 3);

    const Engine::Vector3 radius{.35f, .8f, .35f};
    auto cells = StageCollision::PlayerCells({0, .5f, 0}, radius);
    assert(cells.minX == 0 && cells.maxX == 0 && cells.minY == 1 && cells.maxY == 2);
    cells = StageCollision::PlayerCells({.15f, -.5f, -.1502f}, radius);
    assert(cells.maxX == 0 && cells.minZ == -1 && cells.minY == 0 && cells.maxY == 1);
    assert(StageCollision::PlayerCells({.1502f, .5f, 0}, radius).maxX == 1);
    const auto interpolated = Engine::Math::Lerp(Engine::Vector3{0, 4, -2}, Engine::Vector3{8, 0, 6}, .25f);
    assert(interpolated.x == 2 && interpolated.y == 3 && interpolated.z == 0);
    const auto color = Engine::Math::Lerp(Engine::Vector4{0, 0, 0, 0}, Engine::Vector4{1, .5f, 0, 1}, .5f);
    assert(color.x == .5f && color.y == .25f && color.w == .5f);
    assert(Engine::Math::Lerp(2, 4, 1.5f) == 5); // 補間の範囲制限は呼出側で維持する。
    std::cout << "PASS: shared graphics descriptors, vertex layouts, cell boundaries and interpolation contracts\n";
}
