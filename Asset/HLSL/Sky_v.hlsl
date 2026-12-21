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
    float3 v_position : TEXCOORD2;
};

struct UniformBufferObject
{
    float4x4 mvp;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    float4 WVP_pos = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));
    output.position = WVP_pos.xyww;
    output.v_position = input.inPosition;
    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    return output;
}
