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
    float2 TU_IBLGamma;
    float TU_DiffuseIBLScale;
    float TU_SpecularIBLScale;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

struct UniformBufferObject
{
    float4x4 VP;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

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
Texture2D<float4> RT_Ao : register(t7);
SamplerState RT_AoSampler : register(s7);

Texture2D<float4> environmentMap : register(t8);
SamplerState environmentMapSampler : register(s8);
Texture2D<float4> prefilterMap : register(t9);
SamplerState prefilterMapSampler : register(s9);
Texture2D<uint> RT_HiZ : register(t10);

float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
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

// A ray past the entire tile by more than the hit tolerance must backtrack.
// Fall back to full resolution when filtering could cross a tile boundary.
float traceDepth(float2 uv, float rayZ, float epsilon, bool coarse)
{
    float2 size = t_shaderUnifom.TU_winSize;
    float2 p = uv * size;
    uint scale = coarse && any(size > 16) ? 32 : 16;
    uint2 tile = uint2(p) / scale;
    float2 local = p - tile * scale;
    if (all(local >= 0.5) && all(local <= scale - 0.5) && all(p <= size - 0.5))
    {
        if (scale == 32) tile.y += (uint(size.y) + 15) / 16;
        float farZ = LinearizeDepth(asfloat(RT_HiZ.Load(int3(tile, 0))));
        if (rayZ > farZ + epsilon) return farZ;
    }
    return LinearizeDepth(RT_depth.SampleLevel(RT_depthSampler, uv, 0).r);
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

float getDist( float nonLinearDepth)
{
    float near = t_shaderUnifom.TU_camInfo.x;
    float far = t_shaderUnifom.TU_camInfo.y;
    float linearDepth = LinearizeDepth(nonLinearDepth);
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
    float fogFactor = getFogFactorByDist(t_shaderUnifom.fog_near, t_shaderUnifom.fog_far, getDist(depth));
    float3 worldPos = getWorldPosFromDepth(input, depth).xyz;
    float heightFactor = 1.0 - smoothstep(t_shaderUnifom.fog_height_min, t_shaderUnifom.fog_height_max, worldPos.y);
    float finalFogFactor = heightFactor * fogFactor;
    return finalFogFactor;
}

static const float RADIUS = 0.8;

static const float SOFTNESS = 0.45;

#define PI (3.14159264)
#define MIN_ROUGHNESS (0.04)
float4 dualParobolidSampleLOD(Texture2D<float4> tex, SamplerState texSampler, float3 r, float LODLevel)
{
    float2 uv;
    uv.x = atan2(r.x, r.z) / PI;
    uv.y = r.y;
    uv= uv* 0.5 + 0.5;
    uv.y = 1.0 -uv.y;
    return tex.SampleLevel(texSampler, uv, LODLevel);
}

float3 EnvBRDFApprox( float3 SpecularColor, float Roughness, float NoV )
{
    const float4 c0 = float4(-1, -0.0275, -0.572, 0.022);
    const float4 c1 = float4(1, 0.0425, 1.04, -0.04);
    float4 r = Roughness * c0 + c1;
    float a004 = min( r.x * r.x, exp2( -9.28 * NoV ) ) * r.x + r.y;
    float2 AB = float2(-1.04, 1.04) * a004 + r.zw;
    AB.y *= clamp( 50.0 * SpecularColor.g, 0, 1);
    return SpecularColor * AB.x + AB.y;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float depth = RT_depth.Sample(RT_depthSampler, getScreenCoord(input)).r;
    float3 normal = RT_normal.Sample(RT_normalSampler, getScreenCoord(input) ).xyz;
    if(length(normal) < 0.00001)
    {
        discard;
    }
    float3 worldPos = getWorldPosFromDepth(input, depth).xyz;
    float3 viewDir = normalize(worldPos - t_shaderUnifom.TU_camPos.xyz);
    float3 reflectDir = reflect(viewDir, normalize(normal));
    reflectDir = normalize(reflectDir);
    float3 stepWorldPos = worldPos;
    float3 reflectColor = float3(0, 0, 0);
    float isHit = 0.0;
    depth = LinearizeDepth(depth);
    float stepLength = 1.5;
    float stepDirection = 1.0;
    float3 albedo = RT_albedo.Sample(RT_albedoSampler, input.v_texcoord).rgb;
    float3 mixMap = RT_mix.Sample(RT_mixSampler, getScreenCoord(input)).rgb;
    float metallic = mixMap.y;
    float Roughness = mixMap.x;
    Roughness = max(Roughness, MIN_ROUGHNESS);
    float epsilon = 0.0001;
    float NoV = max(0.0, abs(dot(normal, -viewDir)));

    if(depth < 1.0)
    {
        for(int i = 0; i < 32; i++)
        {

            stepWorldPos += reflectDir * stepLength * stepDirection;

            float4 projectedPos = mul(t_ObjectUniform.VP, float4(stepWorldPos, 1.0));
            if (projectedPos.w <= 0) break;
            projectedPos.xyz /= projectedPos.w;
            float2 newUV = projectedPos.xy;
            newUV = newUV * 0.5 + (float2)(0.5);
            if(newUV.x > 1.0 || newUV.x < 0.0 || newUV.y > 1.0 || newUV.y < 0.0)
            {
                break;
            }

            projectedPos.z = LinearizeDepth(projectedPos.z);
            float currDepth = traceDepth(newUV, projectedPos.z, epsilon, stepLength > 1.5);
            if(projectedPos.z > currDepth)
            {
                if(abs(projectedPos.z - currDepth) < epsilon)
                {
                    reflectColor = RT_SceneCopy.SampleLevel(RT_SceneCopySampler, newUV, 0).rgb;
                    float faceFade = NoV;
                    isHit = clamp(1.0 - (i / 31.0) * 0.8, 0.0, 1.0);
                    isHit *= (1.0 - Roughness);
                    break;
                }
                else
                {
                    stepLength *= 0.5;
                    stepDirection = -1.0;

                    epsilon += 0.00002;
                    epsilon = min(epsilon, 0.0002);
                }
            }
            else
            {
                stepLength *= 1.5;
                stepDirection = 1.0;
            }
        }
    }

    float AO = RT_Ao.Sample(RT_AoSampler, getScreenCoord(input) ).x;
    float3 F0 = (float3)(0.08);
    F0 = lerp(F0, albedo, metallic);
    float3 diffuseColor = albedo - albedo * metallic;
    const float MAX_REFLECTION_LOD = 8.0;
    float3 reflectionVector = normalize(reflect(viewDir, normal));

    float3 ambientDiffuse = 0;
    if (t_shaderUnifom.TU_DiffuseIBLScale > 0)
    {
        float3 irradiance = dualParobolidSampleLOD(environmentMap, environmentMapSampler, normal, 0).rgb;
        irradiance = pow(max(irradiance, (float3)(0.0)), (float3)(t_shaderUnifom.TU_IBLGamma.x));
        ambientDiffuse = diffuseColor * irradiance * t_shaderUnifom.TU_DiffuseIBLScale;
    }
    float3 prefilteredColor = dualParobolidSampleLOD(prefilterMap, prefilterMapSampler, reflectionVector,Roughness *MAX_REFLECTION_LOD).rgb;
    prefilteredColor = pow(max(prefilteredColor, (float3)(0.0)), (float3)(t_shaderUnifom.TU_IBLGamma.y));
    float3 ambientSpecular =  EnvBRDFApprox(F0, Roughness, NoV) * prefilteredColor * t_shaderUnifom.TU_SpecularIBLScale;
    float3 ambient = (ambientDiffuse * AO + lerp(ambientSpecular, F0 * reflectColor, isHit) * AO);

    output.out_Color = float4(ambient, 1.0);
    return output;
}
