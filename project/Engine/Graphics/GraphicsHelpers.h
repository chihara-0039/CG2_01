#pragma once
#include <d3d12.h>
#include <dxcapi.h>

namespace Engine {
// D3D12の共通手順をまとめる。用途ごとの描画方式とリソース寿命は呼出側が決める。
namespace GraphicsHelpers {
// CPU/GPUの可視ノード設定を、すべてのバッファで同じ規則にする。
inline D3D12_HEAP_PROPERTIES HeapProperties(D3D12_HEAP_TYPE type) {
    D3D12_HEAP_PROPERTIES properties{};
    properties.Type = type;
    properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    properties.CreationNodeMask = 1;
    properties.VisibleNodeMask = 1;
    return properties;
}
// サイズと用途だけを受け取り、バッファの共通記述を組み立てる。
inline D3D12_RESOURCE_DESC BufferDescription(UINT64 bytes, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE) {
    D3D12_RESOURCE_DESC description{};
    description.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    description.Width = bytes;
    description.Height = 1;
    description.DepthOrArraySize = 1;
    description.MipLevels = 1;
    description.SampleDesc.Count = 1;
    description.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    description.Flags = flags;
    return description;
}
// 定数バッファに必要な256バイト境界へ切り上げる。
constexpr UINT64 ConstantBufferSize(UINT64 bytes) {
    constexpr UINT64 kAlignment = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
    return (bytes + kAlignment - 1) & ~(kAlignment - 1);
}
// 対象と遷移前後の状態を明示し、バリアの初期化漏れを防ぐ。
inline D3D12_RESOURCE_BARRIER TransitionBarrier(ID3D12Resource *resource, D3D12_RESOURCE_STATES before,
                                                D3D12_RESOURCE_STATES after,
                                                UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    barrier.Transition.Subresource = subresource;
    return barrier;
}
// 記述の生成と発行を一組にし、すべてのリソース遷移で共通に使う。
inline void Transition(ID3D12GraphicsCommandList *commands, ID3D12Resource *resource, D3D12_RESOURCE_STATES before,
                       D3D12_RESOURCE_STATES after, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) {
    const auto barrier = TransitionBarrier(resource, before, after, subresource);
    commands->ResourceBarrier(1, &barrier);
}
// 描画前のヒープ・ルート署名・PSO・プリミティブ設定の順序を統一する。
inline void BindTrianglePipeline(ID3D12GraphicsCommandList *commands, ID3D12RootSignature *signature,
                                 ID3D12PipelineState *pipeline, ID3D12DescriptorHeap *textureHeap = nullptr) {
    if (textureHeap) {
        ID3D12DescriptorHeap *heaps[] = {textureHeap};
        commands->SetDescriptorHeaps(1, heaps);
    }
    commands->SetGraphicsRootSignature(signature);
    commands->SetPipelineState(pipeline);
    commands->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
// シェーダーと頂点形式の接続だけを設定し、透過や深度の違いを混ぜない。
inline void SetMeshShaders(D3D12_GRAPHICS_PIPELINE_STATE_DESC &pipeline, ID3D12RootSignature *signature,
                           const D3D12_INPUT_LAYOUT_DESC &layout, IDxcBlob *vertex, IDxcBlob *pixel) {
    pipeline.pRootSignature = signature;
    pipeline.InputLayout = layout;
    pipeline.VS = {vertex->GetBufferPointer(), vertex->GetBufferSize()};
    pipeline.PS = {pixel->GetBufferPointer(), pixel->GetBufferSize()};
}
// カリング方式は呼出側に残し、共通の面描画設定を適用する。
inline void SetSolidRasterizer(D3D12_GRAPHICS_PIPELINE_STATE_DESC &pipeline, D3D12_CULL_MODE cull) {
    pipeline.RasterizerState.CullMode = cull;
    pipeline.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pipeline.RasterizerState.FrontCounterClockwise = TRUE;
}
// 通常・影・壁越し表示の深度規則を、引数で区別して設定する。
inline void SetDepth(D3D12_GRAPHICS_PIPELINE_STATE_DESC &pipeline, BOOL enabled, D3D12_DEPTH_WRITE_MASK write,
                     D3D12_COMPARISON_FUNC comparison, DXGI_FORMAT format) {
    pipeline.DepthStencilState.DepthEnable = enabled;
    pipeline.DepthStencilState.DepthWriteMask = write;
    pipeline.DepthStencilState.DepthFunc = comparison;
    pipeline.DSVFormat = format;
}
// 単一のカラー出力を持つ三角形パイプラインの共通設定。
inline void SetTriangleTarget(D3D12_GRAPHICS_PIPELINE_STATE_DESC &pipeline, DXGI_FORMAT format) {
    pipeline.NumRenderTargets = 1;
    pipeline.RTVFormats[0] = format;
    pipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pipeline.SampleDesc.Count = 1;
    pipeline.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
}
} // namespace GraphicsHelpers

} // namespace Engine
