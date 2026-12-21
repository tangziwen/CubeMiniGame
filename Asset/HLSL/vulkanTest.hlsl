struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
};

struct VSOutput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

struct UniformBufferObject
{
    float4x4 mvp;
};
ConstantBuffer<UniformBufferObject> ubo : register(b0);

Texture2D<float4> testTexture : register(t1);
SamplerState testSampler : register(s1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    output.position = mul(ubo.mvp, float4(input.inPosition, 1.0));

    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    return output;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output = (PSOutput)0;
    output.out_Color = testTexture.Sample(testSampler, input.v_texcoord) * float4(input.fragColor.rgb, 1.0);
    return output;
}
