struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
    float3 inNormal : ATTRIBUTE3;
    float3 inTangent : ATTRIBUTE4;
#ifdef FLAG_EnableInstanced
    float4 instanceColumn0 : ATTRIBUTE8;
    float4 instanceColumn1 : ATTRIBUTE9;
    float4 instanceColumn2 : ATTRIBUTE10;
    float4 instanceColumn3 : ATTRIBUTE11;
    float4 a_instance_offset2 : ATTRIBUTE12;
#endif
};

struct VSOutput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
    float3 v_color : TEXCOORD4;
};

struct PSOutput
{
    float4 out_albedo : SV_Target0;
    float4 out_position : SV_Target1;
    float4 out_normal : SV_Target2;
    float4 out_mix : SV_Target3;
};

struct UniformBufferObjectMat
{
    float4 TU_color;
    float TU_roughness;
    float TU_metallic;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

struct UniformBufferObject
{
    float4x4 mvp;
    float4x4 wv;
    float4x4 TU_mMatrix;
    float4x4 view;
    float4x4 projection;
    float4 outlineColor;
    float4 tint;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

Texture2D<float4> diffuseMap : register(t1);
SamplerState diffuseMapSampler : register(s1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
#ifdef FLAG_EnableInstanced
    float4x4 a_instance_offset = transpose(float4x4(input.instanceColumn0, input.instanceColumn1, input.instanceColumn2, input.instanceColumn3));
    float4x4 modelMatrix = a_instance_offset;
    output.position = mul(t_ObjectUniform.mvp, mul(modelMatrix, float4(input.inPosition, 1.0)));
    output.v_normal = (mul(t_ObjectUniform.TU_mMatrix, mul(modelMatrix, float4(input.inNormal, 0.0)))).xyz;
    output.v_tangent = (mul(t_ObjectUniform.TU_mMatrix, mul(modelMatrix, float4(clamp(input.inTangent, float3(-1, -1, -1), float3(1, 1, 1)), 0.0)))).xyz;
    output.v_color = input.a_instance_offset2.xyz;
#else
    output.position = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));
    output.v_normal = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inNormal, 0.0))).xyz;
    output.v_tangent = (mul(t_ObjectUniform.TU_mMatrix, float4(clamp(input.inTangent, float3(-1, -1, -1), float3(1, 1, 1)), 0.0))).xyz;
    output.v_color = float3(1.0, 1.0, 1.0);
#endif
    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor * t_shaderUnifom.TU_color * t_ObjectUniform.tint;
    return output;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output;
    output.out_albedo = diffuseMap.Sample(diffuseMapSampler, input.v_texcoord) * input.fragColor * float4(input.v_color, 1.0);
    output.out_position = float4(0, 0, 0, 1);
    output.out_normal = float4(normalize(input.v_normal), 1);
    output.out_mix = float4(t_shaderUnifom.TU_roughness, t_shaderUnifom.TU_metallic, 0, 1);
    return output;
}
