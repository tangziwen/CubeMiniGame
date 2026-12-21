struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
    float4 inOverLayColor : ATTRIBUTE7;
    float4 instanceColumn0 : ATTRIBUTE8;
    float4 instanceColumn1 : ATTRIBUTE9;
    float4 instanceColumn2 : ATTRIBUTE10;
    float4 instanceColumn3 : ATTRIBUTE11;
    float4 a_instance_offset2 : ATTRIBUTE12;
    float4 a_instance_offset3 : ATTRIBUTE13;
};

struct VSOutput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float4 v_fragOverLayColor : TEXCOORD2;
    float4 v_extraInstanceInfo : TEXCOORD3;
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

Texture2D<float4> SpriteTexture : register(t1);
SamplerState SpriteTextureSampler : register(s1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    float4x4 a_instance_offset = transpose(float4x4(input.instanceColumn0, input.instanceColumn1, input.instanceColumn2, input.instanceColumn3));
    float4x4 modelMatrix = a_instance_offset;
    output.position = mul(t_ObjectUniform.mvp, mul(modelMatrix, float4(input.inPosition, 1.0)));

    output.v_texcoord = input.texcoord;

    output.v_fragOverLayColor = input.a_instance_offset2;
    output.v_extraInstanceInfo = input.a_instance_offset3;
    return output;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output = (PSOutput)0;
    float4 color = SpriteTexture.Sample(SpriteTextureSampler, input.v_texcoord);
    output.out_Color = float4(lerp(color.rgb, input.v_fragOverLayColor.rgb, input.v_fragOverLayColor.a).rgb, color.a * input.v_extraInstanceInfo.r);
    return output;
}
