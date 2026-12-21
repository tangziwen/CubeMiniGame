struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
    float3 inNormal : ATTRIBUTE3;
    float3 inTangent : ATTRIBUTE4;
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
    float4x4 modelView = t_ObjectUniform.wv;
    float3 up = transpose(modelView)[1].xyz;
    float3 front = float3(0, 0, 1);
    if(dot(normalize(up), normalize(front)) > 0.95){
        float3 right = float3(0, 1, 0);
        front = normalize(cross(right, up));
        right = normalize(cross(front, up));
        modelView[0][0] = right.x;
        modelView[1][0] = right.y;
        modelView[2][0] = right.z;

        modelView[0][2] = -front.x;
        modelView[1][2] = -front.y;
        modelView[2][2] = -front.z;
    }
    else
    {
        float3 right = normalize(cross(front, up));
        front = normalize(cross(right, up));
        modelView[0][0] = right.x;
        modelView[1][0] = right.y;
        modelView[2][0] = right.z;

        modelView[0][2] = -front.x;
        modelView[1][2] = -front.y;
        modelView[2][2] = -front.z;
    }
    float4x4 mvp = mul(t_ObjectUniform.projection, modelView);

    output.position = mul(mvp, float4(input.inPosition, 1.0));

    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    output.v_color = 1.0;
    output.v_normal = mul(t_ObjectUniform.TU_mMatrix, float4(input.inNormal, 0.0)).xyz;
    output.v_tangent = mul(t_ObjectUniform.TU_mMatrix, float4(input.inTangent, 0.0)).xyz;
    return output;
}
