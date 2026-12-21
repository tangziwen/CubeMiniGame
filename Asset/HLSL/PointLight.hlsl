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

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

struct UniformBufferObject
{
    float4x4 mvp;
    float4 LightPos;
    float4 LightColor;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

#define NUM_CASCADES 3
struct UniformBufferObjectMat
{
    float4 TU_color;
    float3 TU_camPos;
    float4x4 TU_viewProjectInverted;
    float2 TU_winSize;
    float3 TU_sunDirection;
    float3 TU_sunColor;
    float4x4 TU_LightVP[NUM_CASCADES];
    float4 TU_ShadowMapEnd;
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

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    output.position = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));
    output.v_position = input.inPosition;
    output.v_texcoord = input.texcoord;
    output.fragColor = input.inColor;
    return output;
}

#define Square(x) (x*x)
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
float getBias(float3 normal, float3 dirLight)
{
    return 0.005;
}
float4 step4(float4 value1, float4 value2)
{
    float4 result;
    result.x = step(value1.x, value2.x);
    result.y = step(value1.y, value2.y);
    result.z = step(value1.z, value2.z);
    result.w = step(value1.w, value2.w);
    return result;
}
#define SampleShadowMap(the_sampler, UV, result) result = the_sampler.Sample(shadowIndexSampler, UV).r;
float pcf_3x3(float2 pInLitTC, float litZ, float2 vInvShadowMapWH, Texture2D<float4> shadowIndex, SamplerState shadowIndexSampler)
{
    float2 TexelPos = pInLitTC / vInvShadowMapWH - (float2)(0.5);
    float2 Fraction = frac(TexelPos);
    float2 TexelCenter = floor(TexelPos) + (float2)(0.5);
    float2 Sample00TexelCenter = TexelCenter - float2(1, 1);

    float4 Values0, Values1, Values2, Values3;
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 0))*vInvShadowMapWH, Values0.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 0))*vInvShadowMapWH, Values0.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 0))*vInvShadowMapWH, Values0.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 0))*vInvShadowMapWH, Values0.w );
    Values0 = step4(Values0, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 1))*vInvShadowMapWH, Values1.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 1))*vInvShadowMapWH, Values1.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 1))*vInvShadowMapWH, Values1.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 1))*vInvShadowMapWH, Values1.w );
    Values1 = step4(Values1, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 2))*vInvShadowMapWH, Values2.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 2))*vInvShadowMapWH, Values2.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 2))*vInvShadowMapWH, Values2.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 2))*vInvShadowMapWH, Values2.w );
    Values2 = step4(Values2, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 3))*vInvShadowMapWH, Values3.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 3))*vInvShadowMapWH, Values3.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 3))*vInvShadowMapWH, Values3.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 3))*vInvShadowMapWH, Values3.w );
    Values3 = step4(Values3, float4(litZ, litZ, litZ, litZ));

    float2 VerticalLerp00 = lerp(float2(Values0.x, Values1.x), float2(Values0.y, Values1.y), Fraction.xx);
    float PCFResult00 = lerp(VerticalLerp00.x, VerticalLerp00.y, Fraction.y);
    float2 VerticalLerp10 = lerp(float2(Values0.y, Values1.y), float2(Values0.z, Values1.z), Fraction.xx);
    float PCFResult10 = lerp(VerticalLerp10.x, VerticalLerp10.y, Fraction.y);
    float2 VerticalLerp20 = lerp(float2(Values0.z, Values1.z), float2(Values0.w, Values1.w), Fraction.xx);
    float PCFResult20 = lerp(VerticalLerp20.x, VerticalLerp20.y, Fraction.y);

    float2 VerticalLerp01 = lerp(float2(Values1.x, Values2.x), float2(Values1.y, Values2.y), Fraction.xx);
    float PCFResult01 = lerp(VerticalLerp01.x, VerticalLerp01.y, Fraction.y);
    float2 VerticalLerp11 = lerp(float2(Values1.y, Values2.y), float2(Values1.z, Values2.z), Fraction.xx);
    float PCFResult11 = lerp(VerticalLerp11.x, VerticalLerp11.y, Fraction.y);
    float2 VerticalLerp21 = lerp(float2(Values1.z, Values2.z), float2(Values1.w, Values2.w), Fraction.xx);
    float PCFResult21 = lerp(VerticalLerp21.x, VerticalLerp21.y, Fraction.y);

    float2 VerticalLerp02 = lerp(float2(Values2.x, Values3.x), float2(Values2.y, Values3.y), Fraction.xx);
    float PCFResult02 = lerp(VerticalLerp02.x, VerticalLerp02.y, Fraction.y);
    float2 VerticalLerp12 = lerp(float2(Values2.y, Values3.y), float2(Values2.z, Values3.z), Fraction.xx);
    float PCFResult12 = lerp(VerticalLerp12.x, VerticalLerp12.y, Fraction.y);
    float2 VerticalLerp22 = lerp(float2(Values2.z, Values3.z), float2(Values2.w, Values3.w), Fraction.xx);
    float PCFResult22 = lerp(VerticalLerp22.x, VerticalLerp22.y, Fraction.y);

    return (PCFResult00 + PCFResult10 + PCFResult20 + PCFResult01 + PCFResult11 + PCFResult21 + PCFResult02 + PCFResult12 + PCFResult22) * .11111;
}
float CalcShadowFactor(Texture2D<float4> depthSampler, SamplerState depthState, float4 LightSpacePos, float3 surfaceNormal, float3 lightDir)
{
    float3 ProjCoords = LightSpacePos.xyz / LightSpacePos.w;
    float2 UVCoords;
    UVCoords.x =0.5 * ProjCoords.x + 0.5;
    UVCoords.y = 0.5 * ProjCoords.y + 0.5;
    float z = ProjCoords.z;
    if (UVCoords.x < 0 || UVCoords.x > 1 || UVCoords.y < 0 || UVCoords.y > 1)
        return 1.0;
    return clamp(1.0 - pcf_3x3(UVCoords.xy, z, float2(1.0 / 1024.0, 1.0 / 1024.0), depthSampler, depthState), 0.1, 1.0);
}
float2 getScreenCoord(VSOutput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}

float4 getWorldPosFromDepth(float depthValue, float2 uv)
{
  float4 clipSpaceLocation;
  clipSpaceLocation.xy = uv * 2.0 - 1.0;
  clipSpaceLocation.z = depthValue;
  clipSpaceLocation.w = 1.0;
  float4 homogenousLocation = mul(t_shaderUnifom.TU_viewProjectInverted, clipSpaceLocation);
  return float4(homogenousLocation.xyz / homogenousLocation.w, 1.0);
}

float LinearizeDepth(float near, float far, float depth)
{

    float Zndc = depth * 2.0 - 1.0;

    float Zeye = (2.0 * near * far) / (far + near - Zndc * (far - near));
    return (Zeye - near)/ ( far - near);
}

float getFogFactor(float start, float end, float dist)
{
    return clamp((dist - start)/ (end - start), 0.0, 1.0);
}

float getFogFactorEXP(float density, float dist)
{
    return 1.0 - 1.0/pow(2.71828,pow(dist * density, 2.0));
}

float DistributionGGX(float3 N, float3 H, float roughness)
{
    float a      = roughness*roughness;
    float a2     = a*a;
    float NdotH  = max(dot(N, H), 0.0);
    float NdotH2 = NdotH*NdotH;

    float nom   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / denom;
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;

    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / denom;
}
float GeometrySmith(float3 N, float3 V, float3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2  = GeometrySchlickGGX(NdotV, roughness);
    float ggx1  = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}

float3 fresnelSchlick(float cosTheta, float3 F0)
{
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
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

float3 calculateLightPBR(float3 albedo, float metallic, float3 N, float3 L, float3 lightColor,float3 V,float Roughness, float shadowFactor)
{
    L = -L;
    float3 F0 = (float3)(0.04);
    F0 = lerp(F0, albedo, metallic);

    float NoV = max(0.0, dot(N, V));

    float3 H = normalize(V + L);
    float3 radiance     = lightColor;
    Roughness = max(Roughness, MIN_ROUGHNESS);

    float NDF = DistributionGGX(N, H, Roughness);

    float G   = GeometrySmith(N, V, L, Roughness);
    float3 F    = fresnelSchlick(max(dot(H, V), 0.0), F0);

    float3 kS = F;
    float3 kD = (float3)(1.0) - kS;
    kD *= 1.0 - metallic;

    float3 nominator    = (float3)(NDF)* G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0);
    float3 specular     = nominator / max(denominator, 0.001);

    float NdotL = max(dot(N, L), 0.0);

    return (kD * albedo / PI + specular) * radiance * NdotL * shadowFactor;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output = (PSOutput)0;
    float2 uv = getScreenCoord(input);
    float3 albedo = RT_albedo.Sample(RT_albedoSampler, uv).rgb;
    float3 normal = RT_normal.Sample(RT_normalSampler, uv).rgb;
    if (dot(normal, normal) < 1e-8)
    {
        discard;
    }
    float depth = RT_depth.Sample(RT_depthSampler, uv).x;
    float3 mixMap = RT_mix.Sample(RT_mixSampler, uv).rgb;
    float metallic = mixMap.y;
    float roughness = mixMap.x;
    float dFactor = step(depth, 0.99999);
    float4 worldPos = getWorldPosFromDepth(depth, uv);
    float3 worldView = normalize(t_shaderUnifom.TU_camPos.xyz - worldPos.xyz);
    float shadowFactor = 1.0;
    float dist = length(worldPos.xyz - t_ObjectUniform.LightPos.xyz);
    float linearFactor = 1.0 - clamp(dist / t_ObjectUniform.LightPos.w, 0, 1);
    float3 resultColor = calculateLightPBR(albedo, metallic, normalize(normal), normalize(worldPos.xyz - t_ObjectUniform.LightPos.xyz), t_ObjectUniform.LightColor.xyz * pow(linearFactor, 2.0), normalize(worldView), roughness, shadowFactor);
    output.out_Color = float4(lerp(float3(0, 0, 0), resultColor, (float3)(dFactor)), 1.0);
    return output;
}
