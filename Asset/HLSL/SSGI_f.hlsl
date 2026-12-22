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
    float4x4 TU_VP;
    float4 TU_camInfo;
    int TU_FrameIndex;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

Texture2D<float4> RT_SceneCopy : register(t1);
SamplerState RT_SceneCopySampler : register(s1);
Texture2D<float4> RT_depth : register(t2);
SamplerState RT_depthSampler : register(s2);
Texture2D<float4> RT_normal : register(t3);
SamplerState RT_normalSampler : register(s3);
Texture2D<float4> RT_albedo : register(t4);
SamplerState RT_albedoSampler : register(s4);
Texture2D<uint> RT_HiZ : register(t5);

Texture2D<float4> RT_Ao : register(t7);
SamplerState RT_AoSampler : register(s7);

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

// Use the same 16/32-pixel strips and conservative backtracking test as SSR.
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

float2 UniformSampleDiskConcentric( float2 E )
{
    float2 p = 2 * E - 1;
    float Radius;
    float Phi;
    if( abs( p.x ) > abs( p.y ) )
    {
        Radius = p.x;
        Phi = (PI/4) * (p.y / p.x);
    }
    else
    {
        Radius = p.y;
        Phi = (PI/2) - (PI/4) * (p.x / p.y);
    }
    return float2(Radius * cos( Phi ), Radius * sin( Phi ));
}

float2 Hammersley16( uint Index, uint NumSamples, uint2 Random )
{

    float E1 = frac( float(Index) / NumSamples + float( Random.x ) * (1.0 / 65536.0) );
    float E2 = float( ( reversebits(Index) >> 16 ) ^ Random.y ) * (1.0 / 65536.0);
    return float2(E1, E2);

}

float3x3 GetTangentBasis( float3 TangentZ )
{
    const float Sign = TangentZ.z >= 0 ? 1 : -1;
    const float a = -rcp( Sign + TangentZ.z );
    const float b = TangentZ.x * TangentZ.y * a;

    float3 TangentX = { 1 + Sign * a * pow( TangentZ.x , 2.0), Sign * b, -Sign * TangentZ.x };
    float3 TangentY = { b,  Sign + a * pow( TangentZ.y , 2.0), -TangentZ.y };

    return float3x3( TangentX, TangentY, TangentZ );
}
uint3 Rand3DPCG16(int3 p)
{

    uint3 v = (uint3)(p);

    v = v * 1664525u + 1013904223u;

    v.x += v.y*v.z;
    v.y += v.z*v.x;
    v.z += v.x*v.y;
    v.x += v.y*v.z;
    v.y += v.z*v.x;
    v.z += v.x*v.y;

    return v >> 16u;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float depth = RT_depth.Sample(RT_depthSampler, getScreenCoord(input)).r;
    float3 normal = RT_normal.Sample(RT_normalSampler, getScreenCoord(input) ).xyz;
    float3 baseColor = RT_albedo.Sample(RT_albedoSampler, getScreenCoord(input) ).xyz;
    float3 worldPos = getWorldPosFromDepth(input, depth).xyz;
    float3 viewDir = normalize(worldPos - t_shaderUnifom.TU_camPos.xyz);
    float epsilon = 0.0001;
    float3 totalColor = (float3)(0);
    int NumRays = 4;

    uint2 RandomSeed = Rand3DPCG16(int3(input.position.x, input.position.y, t_shaderUnifom.TU_FrameIndex)).xy;

    if(depth < 1.0 && dot(normal, normal) >= 1e-8)
    {
        for (int j = 0; j < NumRays; j++)
        {

            float2 E = Hammersley16(j, NumRays, RandomSeed);

            float3x3 TangentBasis = GetTangentBasis(normal);
            float3 L;
            L.xy = UniformSampleDiskConcentric( E );
            L.z = sqrt(max(0.0, 1.0 - dot(L.xy, L.xy)));
            L = mul(L, TangentBasis);
            float3 rayDir = L;
            rayDir = normalize(rayDir);
            float3 stepWorldPos = worldPos;
            float isHit = 0.0;
            depth = LinearizeDepth(depth);
            float stepLength = 1.5;
            float stepDirection = 1.0;
            float NoV = max(0.0, abs(dot(normal, -viewDir)));
            float cosTheta = dot(rayDir, normal);
            float PDF = 1.0;
            for(int i = 0; i < 8; i++)
            {

                stepWorldPos += rayDir * stepLength * stepDirection;

                float4 projectedPos = mul(t_shaderUnifom.TU_VP, float4(stepWorldPos, 1.0));
                if (projectedPos.w <= 0) break;
                projectedPos.xyz /= projectedPos.w;
                float2 newUV = projectedPos.xy;
                newUV = newUV * 0.5 + (float2)(0.5);
                projectedPos.z = LinearizeDepth(projectedPos.z);
                if(newUV.x > 1.0 || newUV.x < 0.0 || newUV.y > 1.0 || newUV.y < 0.0 || projectedPos.z >= 1.0)
                {
                    break;
                }

                float currDepth = traceDepth(newUV, projectedPos.z, epsilon, stepLength > 1.5);
                if (currDepth >= 1.0) break;
                if(projectedPos.z > currDepth)
                {
                    if(abs(projectedPos.z - currDepth) < epsilon)
                    {
                        float brdf = 1.0 / 3.1416;
                        float3 sceneColor = RT_SceneCopy.SampleLevel(RT_SceneCopySampler, newUV, 0).rgb;
                        totalColor += (baseColor * brdf * sceneColor) / PDF;
                        isHit = 1.0;
                        break;
                    }
                    else
                    {
                        stepLength *= 0.5;
                        stepDirection = -1.0;

                        epsilon += 0.00001;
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
        totalColor /= (float3)(NumRays);
    }
    output.out_Color = float4(totalColor, 1.0);
    return output;
}
