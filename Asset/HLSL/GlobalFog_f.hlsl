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

Texture2D<float4> RT_albedo : register(t1);
SamplerState RT_albedoSampler : register(s1);
Texture2D<float4> RT_position : register(t2);
SamplerState RT_positionSampler : register(s2);
Texture2D<float4> RT_normal : register(t3);
SamplerState RT_normalSampler : register(s3);
Texture2D<float4> RT_mix : register(t4);
SamplerState RT_mixSampler : register(s4);
Texture2D<float4> RT_depth : register(t5);
SamplerState RT_depthSampler : register(s5);

Texture2D<float4> environmentMap : register(t6);
SamplerState environmentMapSampler : register(s6);
Texture2D<float4> prefilterMap : register(t7);
SamplerState prefilterMapSampler : register(s7);

float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}

float LinearizeDepth(float near, float far, float depth)
{

    float Zndc = depth;

    float Zeye = (2.0 * near * far) / (far + near - Zndc * (far - near));
    return (Zeye - near)/ ( far - near);
}

float4 getWorldPosFromDepth(PSInput input, float depthValue)
{
  float4 clipSpaceLocation;
  clipSpaceLocation.xy = input.v_texcoord * 2.0 - 1.0;
  clipSpaceLocation.z = depthValue;
  clipSpaceLocation.w = 1.0;
  float4 homogenousLocation = mul(t_shaderUnifom.TU_viewProjectInverted, clipSpaceLocation);
  return float4(homogenousLocation.xyz / homogenousLocation.w, 1.0);
}

float getDist(float near, float far, float nonLinearDepth)
{
    float linearDepth = LinearizeDepth(near, far, nonLinearDepth);
    return near + (far - near) * linearDepth;
}

float getFogFactorByDist(float start, float end, float dist)
{
    return clamp((dist - start)/ (end - start), 0.0, 1.0);
}

float getFogFactorEXP(float density, float dist)
{
    return 1.0 - 1.0/pow(2.71828,pow(dist * density, 2.0));
}

float getFogFactor(PSInput input, float depth)
{
    float fogFactor = getFogFactorByDist(t_shaderUnifom.fog_near, t_shaderUnifom.fog_far, getDist(t_shaderUnifom.TU_camInfo.x, t_shaderUnifom.TU_camInfo.y, depth));
    float3 worldPos = getWorldPosFromDepth(input, depth).xyz;
    float heightFactor = 1.0 - smoothstep(t_shaderUnifom.fog_height_min, t_shaderUnifom.fog_height_max, worldPos.y);
    float finalFogFactor = heightFactor * fogFactor;
    return finalFogFactor;
}

static const float RADIUS = 0.8;

static const float SOFTNESS = 0.45;

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float depth = RT_depth.Sample(RT_depthSampler, getScreenCoord(input)).r;
    float fogFactor = getFogFactor(input, depth);
    float3 worldPos = getWorldPosFromDepth(input, depth).xyz;
    output.out_Color = float4(t_shaderUnifom.fog_color.rgb, fogFactor);
    return output;
}
