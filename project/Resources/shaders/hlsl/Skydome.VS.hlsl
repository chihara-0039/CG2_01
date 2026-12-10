struct VertexShaderOutput {
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float4 lightSpacePosition : POSITION0;
    float4 color : COLOR0;
    float3 worldPosition : POSITION1; // ワールド空間の位置を追加
};

struct TransformationMatrix {
    float4x4 wvp;
    float4x4 world;
    float4x4 lightViewProjection;
};

ConstantBuffer<TransformationMatrix> gTransformationMatrix : register(b0);

struct VertexSgaderInput {
    float4 position : POSITION0;
    float2 texcoord : TEXCOORD0;
    float4 color : COLOR0;
    float3 normal : NORMAL0;
};

// 空のドームをカメラ空間へ変換し、背景用の位置とUVを渡す。
VertexShaderOutput main(VertexSgaderInput input) {
    VertexShaderOutput output;
    output.position = mul(input.position, gTransformationMatrix.wvp).xyww;
    output.texcoord = input.texcoord;
    output.color = input.color;
    output.normal = normalize(mul((float3x3)gTransformationMatrix.world, input.normal));

    // その世界座標を「ライト視点の行列」で変換してピクセルシェーダーに送る
    float4 worldPos = mul(input.position, gTransformationMatrix.world);

    output.lightSpacePosition = mul(worldPos, gTransformationMatrix.lightViewProjection);
    output.worldPosition = worldPos.xyz;

    return output;
}
