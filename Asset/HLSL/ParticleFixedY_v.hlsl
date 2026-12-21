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
    float4 instanceColor : ATTRIBUTE12;
#endif
};

struct VSOutput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
    float4 v_color : TEXCOORD4;
};

struct UniformBufferObjectMat
{
    float4 TU_color;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

struct UniformBufferObject
{
    float4x4 mvp;
    float4x4 wv;
    float4x4 TU_mMatrix;
    float4x4 view;
    float4x4 projection;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
#ifdef FLAG_EnableInstanced
    output.v_color = input.instanceColor;
    float3 cameraRight = float3(t_ObjectUniform.view[0][0], 0.0, t_ObjectUniform.view[0][2]);
    cameraRight = normalize(cameraRight);
    float3 up = float3(0.0, 1.0, 0.0);
    float3 center = input.instanceColumn3.xyz;
    float3 world = center + cameraRight * input.inPosition.x * length(input.instanceColumn0.xyz)
        + up * input.inPosition.y * length(input.instanceColumn1.xyz);
    output.position = mul(t_ObjectUniform.projection, mul(t_ObjectUniform.view, float4(world, 1.0)));
    output.v_tangent = cameraRight;
    output.v_normal = cross(cameraRight, up);
#else
    output.v_color = 1.0;
    output.position = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));
    output.v_normal = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inNormal, 0.0))).xyz;
    output.v_tangent = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inTangent, 0.0))).xyz;
#endif
    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    return output;
}
