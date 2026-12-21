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

struct UniformBufferObjectMat
{
    float4 TU_color;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

struct UniformBufferObject
{
    float4x4 mvp;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    output.position = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));

    output.v_texcoord = input.texcoord;

    output.fragColor = input.inColor * t_shaderUnifom.TU_color;
    return output;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output = (PSOutput)0;
    output.out_Color = input.fragColor;
    return output;
}
