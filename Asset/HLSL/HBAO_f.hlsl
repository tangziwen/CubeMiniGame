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
    float3 TU_camPos;
    float4x4 TU_viewProjectInverted;
    float4 TU_camInfo;
    float4 TU_ProjInfo;
    float4 TU_RadiusInfo;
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

Texture2D<float4> RT_SceneCopy : register(t6);
SamplerState RT_SceneCopySampler : register(s6);

Texture2D<float4> environmentMap : register(t7);
SamplerState environmentMapSampler : register(s7);
Texture2D<float4> prefilterMap : register(t8);
SamplerState prefilterMapSampler : register(s8);
Texture2D<float4> jitterTex : register(t9);
SamplerState jitterTexSampler : register(s9);

#define NUM_DIRECTIONS 8
#define NUM_STEPS 4
float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}
float2 getJitterScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= float2(8, 8);
    return tmp;
}

float LinearizeDepth(float depth)
{

    float near = t_shaderUnifom.TU_camInfo.x;
    float far = t_shaderUnifom.TU_camInfo.y;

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

float3 UVToView(float2 uv, float eye_z)
{
  return float3((uv * t_shaderUnifom.TU_ProjInfo.xy + t_shaderUnifom.TU_ProjInfo.zw) * (eye_z), eye_z);
}

float getDist( float nonLinearDepth)
{
    float near = t_shaderUnifom.TU_camInfo.x;
    float far = t_shaderUnifom.TU_camInfo.y;
    float linearDepth = LinearizeDepth(nonLinearDepth);
    return near + (far - near) * linearDepth;
}

float3 FetchViewPos(float2 UV)
{
  float nonlinearZ = RT_depth.SampleLevel(RT_depthSampler, UV,0).x;
  float ViewDepth = getDist(nonlinearZ);
  return UVToView(UV, ViewDepth);
}

float3 MinDiff(float3 P, float3 Pr, float3 Pl)
{
  float3 V1 = Pr - P;
  float3 V2 = P - Pl;
  return (dot(V1,V1) < dot(V2,V2)) ? V1 : V2;
}

float3 ReconstructNormal(float2 UV, float3 P)
{
  float3 Pr = FetchViewPos(UV + float2(1.0 / t_shaderUnifom.TU_winSize.x, 0));
  float3 Pl = FetchViewPos(UV + float2(1.0 / -t_shaderUnifom.TU_winSize.x, 0));
  float3 Pt = FetchViewPos(UV + float2(0, 1.0 / t_shaderUnifom.TU_winSize.y));
  float3 Pb = FetchViewPos(UV + float2(0, 1.0 / -t_shaderUnifom.TU_winSize.y));
  float3 normal = cross(MinDiff(P, Pr, Pl), MinDiff(P, Pt, Pb));
  return normal * rsqrt(max(dot(normal, normal), 1e-30));
}

static const float RADIUS = 0.8;

static const float SOFTNESS = 0.45;

#define PI (3.14159264)
#define MIN_ROUGHNESS (0.04)

float2 RotateDirection(float2 Dir, float2 CosSin)
{
  return float2(Dir.x*CosSin.x - Dir.y*CosSin.y, Dir.x*CosSin.y + Dir.y*CosSin.x);
}

float Falloff(float DistanceSquare)
{

  return DistanceSquare * (-1.0 / t_shaderUnifom.TU_RadiusInfo.y)  + 1.0;
}

#define NOV_Bias 0.15
float computeAO(float3 shadingPoint, float3 marchingPoint, float3 shadingPointNormal)
{

    float3 V = marchingPoint - shadingPoint;
    float VdotV = dot(V, V);
    float NdotV = dot(shadingPointNormal, V) * rsqrt(max(VdotV, 1e-12));
    return clamp(NdotV - NOV_Bias, 0, 1)* clamp(Falloff(VdotV),0,1);
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float3 normal = RT_normal.Sample(RT_normalSampler, getScreenCoord(input)).xyz;
    if (dot(normal, normal) < 1e-8)
    {
        output.out_Color = (float4)(1.0);
        return output;
    }
    float3 viewPos = FetchViewPos(getScreenCoord(input)).xyz;
    float3 normalView = ReconstructNormal(getScreenCoord(input), viewPos);

    const float Alpha = 2.0 * PI / NUM_DIRECTIONS;
    float AO = 0;
    float2 baseUV = getScreenCoord(input);
    for (float DirectionIndex = 0; DirectionIndex < NUM_DIRECTIONS; ++DirectionIndex)
    {
        float Angle = Alpha * DirectionIndex;

        float3 Rand = jitterTex.Sample(jitterTexSampler, getJitterScreenCoord(input) ).xyz;
        Rand.xy = Rand.xy * 2.0 - 1.0;
        float2 Direction = RotateDirection(float2(cos(Angle), sin(Angle)), Rand.xy);
        float pixelRaidusMax = 300;

        float pixelRadius = (t_shaderUnifom.TU_RadiusInfo.x * t_shaderUnifom.TU_winSize.y * 0.5) / (t_shaderUnifom.TU_RadiusInfo.z * viewPos.z);
        pixelRadius = min(pixelRaidusMax, pixelRadius);
        float2 stepUV = baseUV;
        for (float StepIndex = 0; StepIndex < NUM_STEPS; ++StepIndex)
        {
            stepUV += Direction * (pixelRadius / NUM_STEPS)* (1.0 / t_shaderUnifom.TU_winSize.xy) ;

            float3 viewPosA = FetchViewPos(stepUV);
            AO += computeAO(viewPos, viewPosA, normalView);
        }
    }
    AO *= 1.0 / (NUM_DIRECTIONS * NUM_STEPS);
    output.out_Color = float4(float3(1, 1, 1) * (1 - clamp(AO * 2.0, 0.0, 1.0)), 1.0);
    return output;
}
