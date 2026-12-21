struct PSInput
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
    float fog_near;
    float fog_far;
    float fog_height_min;
    float fog_height_max;
    float3 fog_color;
    float2 TU_winSize;
    float4x4 TU_viewProjectInverted;
    float4 TU_camInfo;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

Texture2D<float4> RT_Bloom0 : register(t1);
SamplerState RT_Bloom0Sampler : register(s1);
Texture2D<float4> RT_Bloom1 : register(t2);
SamplerState RT_Bloom1Sampler : register(s2);
Texture2D<float4> RT_Bloom2 : register(t3);
SamplerState RT_Bloom2Sampler : register(s3);

float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}

static const float RADIUS = 0.8;

static const float SOFTNESS = 0.45;

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 bloomColor0 = RT_Bloom0.Sample(RT_Bloom0Sampler, getScreenCoord(input));
    float4 bloomColor1 = RT_Bloom1.Sample(RT_Bloom1Sampler, getScreenCoord(input));
    float4 bloomColor2 = RT_Bloom2.Sample(RT_Bloom2Sampler, getScreenCoord(input));
    output.out_Color = (bloomColor0 + bloomColor1 + bloomColor2) * 0.2;
    return output;
}
