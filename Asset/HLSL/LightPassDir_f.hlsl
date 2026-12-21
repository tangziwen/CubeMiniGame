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
    int TU_ShadowCascadeCount;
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

Texture2D<float4> TU_ShadowMap[3] : register(t8);
SamplerState TU_ShadowMapSampler[3] : register(s8);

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
    float4 bias = float4(0.005, 0.005, 0.005, 0.005);
    float2 TexelPos = pInLitTC / vInvShadowMapWH - (float2)(0.5);
    float2 Fraction = frac(TexelPos);
    float2 TexelCenter = floor(TexelPos) + (float2)(0.5);
    float2 Sample00TexelCenter = TexelCenter - float2(1, 1);

    float4 Values0, Values1, Values2, Values3;
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 0))*vInvShadowMapWH, Values0.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 0))*vInvShadowMapWH, Values0.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 0))*vInvShadowMapWH, Values0.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 0))*vInvShadowMapWH, Values0.w );
    Values0 = step4(Values0 + bias, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 1))*vInvShadowMapWH, Values1.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 1))*vInvShadowMapWH, Values1.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 1))*vInvShadowMapWH, Values1.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 1))*vInvShadowMapWH, Values1.w );
    Values1 = step4(Values1 + bias, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 2))*vInvShadowMapWH, Values2.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 2))*vInvShadowMapWH, Values2.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 2))*vInvShadowMapWH, Values2.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 2))*vInvShadowMapWH, Values2.w );
    Values2 = step4(Values2 + bias, float4(litZ, litZ, litZ, litZ));
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(0, 3))*vInvShadowMapWH, Values3.x );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(1, 3))*vInvShadowMapWH, Values3.y );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(2, 3))*vInvShadowMapWH, Values3.z );
    SampleShadowMap(shadowIndex, (Sample00TexelCenter+float2(3, 3))*vInvShadowMapWH, Values3.w );

    Values3 = step4(Values3 + bias, float4(litZ, litZ, litZ, litZ));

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

float CalcShadowFactor(Texture2D<float4> depthSampler, SamplerState depthState, float3 litUV, float3 surfaceNormal, float3 lightDir)
{
    if (litUV.x < 0 || litUV.x > 1 || litUV.y < 0 || litUV.y > 1)
        return 1.0;
    return clamp(1.0 - pcf_3x3(litUV.xy, litUV.z, float2(1.0 / 2048.0, 1.0 / 2048.0), depthSampler, depthState), 0.1, 1.0);
}
float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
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

float LinearizeDepth(float near, float far, float depth)
{

    float Zndc = depth * 2.0 - 1.0;

    float Zeye = (2.0 * near * far) / (far + near - Zndc * (far - near));
    return (Zeye - near)/ ( far - near);
}

float getDist(PSInput input, float near, float far)
{
    float nonLinearDepth = RT_depth.Sample(RT_depthSampler, input.v_texcoord).r;
    float linearDepth = LinearizeDepth(near, far, nonLinearDepth);
    return near + (far - near) * linearDepth;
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

float Pow5( float x )
{
    float xx = x*x;
    return xx * xx * x;
}

float3 fresnelSchlick(float VoH, float3 specularColor)
{
    float Fc = Pow5( 1 - VoH );

    return clamp( 50.0 * specularColor.g, 0.0, 1.0) * Fc + (1 - Fc) * specularColor;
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

float Vis_Schlick( float roughness, float NoV, float NoL )
{
    float k = (roughness * roughness) * 0.5;
    float Vis_SchlickV = NoV * (1 - k) + k;
    float Vis_SchlickL = NoL * (1 - k) + k;
    return 0.25 / ( Vis_SchlickV * Vis_SchlickL );
}

float3 diffuseLambert(float3 diffuseColor)
{
    return diffuseColor * (1 / PI);

}
float3 calculateLightPBR(float3 albedo, float metallic, float3 N, float3 L, float3 lightColor,float3 V,float Roughness, float shadowFactor)
{
    L = -L;
    float3 F0 = (float3)(0.08);
    F0 = lerp(F0, albedo, metallic);

    float NoV = max(0.0, abs(dot(N, V)));

    float3 H = normalize(V + L);
    float3 radiance     = lightColor;
    Roughness = max(Roughness, MIN_ROUGHNESS);

    float NDF = DistributionGGX(N, H, Roughness);

    float G   = Vis_Schlick(Roughness, NoV, dot(N, L));
    float3 F    = fresnelSchlick(max(dot(H, V), 0.0), F0);

    float3 diffuseColor = albedo - albedo * metallic;
    float3 specular     = (float3)(NDF)* G * F;

    float NdotL = max(dot(N, L), 0.0);

    const float MAX_REFLECTION_LOD = 8.0;
    float3 reflectionVector = normalize(reflect(-V, N));

    float3 irradiance = dualParobolidSampleLOD(environmentMap, environmentMapSampler, N, 0).rgb;
    float3 prefilteredColor = dualParobolidSampleLOD(prefilterMap, prefilterMapSampler, reflectionVector,Roughness *MAX_REFLECTION_LOD).rgb;
    irradiance = pow(irradiance, (float3)(2.2));
    prefilteredColor = pow(prefilteredColor, (float3)(2.2));
    float3 ambientDiffuse = diffuseColor * irradiance;
    float3 ambientSpecular =  EnvBRDFApprox(F0, Roughness, NoV) * prefilteredColor;
    float3 ambient = (ambientDiffuse + ambientSpecular);
    return (diffuseLambert(diffuseColor) + specular) * radiance * NdotL * shadowFactor;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float3 normal = RT_normal.Sample(RT_normalSampler, input.v_texcoord).rgb;

    if (dot(normal, normal) < 1e-8)
    {
        output.out_Color = float4(0.0, 0.0, 0.0, 1.0);
        return output;
    }
    float3 albedo = RT_albedo.Sample(RT_albedoSampler, input.v_texcoord).rgb;
    float depth = RT_depth.Sample(RT_depthSampler, input.v_texcoord).x;
    float3 mixMap = RT_mix.Sample(RT_mixSampler, input.v_texcoord).rgb;
    float metallic = mixMap.y;
    float roughness = mixMap.x;
    float dFactor = step(depth, 0.99999);
    float4 worldPos = getWorldPosFromDepth(input, depth);
    float3 worldView = normalize(t_shaderUnifom.TU_camPos.xyz - worldPos.xyz);
    float shadowFactor = 1.0;

    [unroll]
    for (int i = 0; i < NUM_CASCADES; ++i)
    {
        if (i >= t_shaderUnifom.TU_ShadowCascadeCount) break;
        float4 litUV = mul(t_shaderUnifom.TU_LightVP[i], worldPos);

        litUV.x = litUV.x * 0.5 + 0.5;
        litUV.y = litUV.y * 0.5 + 0.5;

        if(litUV.x > 0.0 && litUV.x < 1.0 && litUV.y > 0.0 && litUV.y < 1.0 && litUV.z > 0.0 && litUV.z <= 1.0)
        {
            shadowFactor = CalcShadowFactor(TU_ShadowMap[i], TU_ShadowMapSampler[i], litUV.xyz, normal, t_shaderUnifom.TU_sunDirection);
            break;
        }
    }

    float3 resultColor = calculateLightPBR(albedo, metallic, normalize(normal), normalize(t_shaderUnifom.TU_sunDirection), t_shaderUnifom.TU_sunColor, normalize(worldView), roughness, shadowFactor);
    output.out_Color = float4(lerp(float3(0, 0, 0), resultColor, (float3)(dFactor)), 1.0);
    return output;
}
