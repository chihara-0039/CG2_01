struct VertexShaderInput {
    float4 position : POSITION0;
};

struct VertexShaderOutput {
    float4 position : SV_POSITION;
};

struct InstanceData {
    float4x4 world;
    float4 color;
    float shininess;
    float metallic;
    float emissive;
    float3 padding;
};

struct ViewProjectionMatrix {
    float4x4 viewProjection;
    float4x4 lightViewProjection;
};

ConstantBuffer<ViewProjectionMatrix> gViewProjection : register(b0);
StructuredBuffer<InstanceData> gInstances : register(t2);

// インスタンスの変換を適用し、頂点を光源の投影空間へ送る。
VertexShaderOutput main(VertexShaderInput input, uint instanceId : SV_InstanceID) {
    VertexShaderOutput output;
    float4x4 worldMatrix = gInstances[instanceId].world;
    float4x4 lightWVP = mul(worldMatrix, gViewProjection.lightViewProjection);
    output.position = mul(input.position, lightWVP);
    return output;
}
