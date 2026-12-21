struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
    float3 inNormal : ATTRIBUTE3;
    float3 inTangent : ATTRIBUTE4;
    float4 instanceColumn0 : ATTRIBUTE8;
    float4 instanceColumn1 : ATTRIBUTE9;
    float4 instanceColumn2 : ATTRIBUTE10;
    float4 instanceColumn3 : ATTRIBUTE11;
    float4 a_instance_offset2 : ATTRIBUTE12;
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
    float4x4 a_instance_offset = transpose(float4x4(input.instanceColumn0, input.instanceColumn1, input.instanceColumn2, input.instanceColumn3));
    float4x4 modelMatrix = mul(t_ObjectUniform.TU_mMatrix, a_instance_offset);

    modelMatrix[0][3] = a_instance_offset[0][3];
    modelMatrix[1][3] = a_instance_offset[1][3];
    modelMatrix[2][3] = a_instance_offset[2][3];

    float4x4 modelView = mul(t_ObjectUniform.view, modelMatrix);

    modelView[0][0] = length( float3(a_instance_offset[0][0], a_instance_offset[1][0], a_instance_offset[2][0])) ;
    modelView[1][0] = 0.0;
    modelView[2][0] = 0.0;

    modelView[0][1] = 0.0;
    modelView[1][1] = length( float3(a_instance_offset[0][1], a_instance_offset[1][1], a_instance_offset[2][1]));
    modelView[2][1] = 0.0;

    modelView[0][2] = 0.0;
    modelView[1][2] = 0.0;
    modelView[2][2] = length( float3(a_instance_offset[0][2], a_instance_offset[1][2], a_instance_offset[2][2]));

    output.position = mul(t_ObjectUniform.projection, mul(modelView, float4(input.inPosition, 1.0)));

    output.v_normal = (mul(t_ObjectUniform.TU_mMatrix, mul(modelMatrix, float4(input.inNormal, 0.0)))).xyz;
    output.v_tangent = (mul(t_ObjectUniform.TU_mMatrix, mul(modelMatrix, float4(input.inTangent, 0.0)))).xyz;
    output.v_color = input.a_instance_offset2;
    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    return output;
}
