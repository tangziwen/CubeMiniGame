struct MaterialUniform
{
    float4x4 TU_viewProjectInverted;
    float4x4 TU_Project;
    float4x4 TU_view;
    float3 gKernel[64];
    float AO_distant;
    float AO_strength;
    float AO_bias;
};
ConstantBuffer<MaterialUniform> t_shaderUnifom : register(b0);
Texture2D<float4> TU_Depth : register(t2);
SamplerState TU_DepthSampler : register(s2);
Texture2D<float4> TU_normalBuffer : register(t3);
SamplerState TU_normalBufferSampler : register(s3);
Texture2D<float4> gNoise : register(t5);
SamplerState gNoiseSampler : register(s5);

float3 viewPosition(float2 uv)
{
    float depth = TU_Depth.SampleLevel(TU_DepthSampler, uv, 0).r;
    float4 world = mul(t_shaderUnifom.TU_viewProjectInverted, float4(uv * 2.0 - 1.0, depth, 1.0));
    return mul(t_shaderUnifom.TU_view, world / world.w).xyz;
}

float4 PSMain(float2 uv : TEXCOORD1) : SV_Target0
{
    uint width, height;
    TU_Depth.GetDimensions(width, height);
    float3 position = viewPosition(uv);
    float3 normal = TU_normalBuffer.Sample(TU_normalBufferSampler, uv).rgb;
    normal = normalize(mul(t_shaderUnifom.TU_view, float4(normal, 0)).xyz);
    float3 noise = normalize(gNoise.Sample(gNoiseSampler, uv * float2(width, height) / 4.0).xyz);
    float3 tangent = normalize(noise - normal * dot(noise, normal));
    float3x3 basis = float3x3(tangent, cross(normal, tangent), normal);
    float occlusion = 0.0;
    for (int i = 0; i < 64; ++i)
    {
        float3 samplePos = position + mul(t_shaderUnifom.gKernel[i], basis) * t_shaderUnifom.AO_distant;
        float4 clipPos = mul(t_shaderUnifom.TU_Project, float4(samplePos, 1.0));
        float depth = viewPosition(saturate(clipPos.xy / clipPos.w * 0.5 + 0.5)).z;
        float range = smoothstep(0.0, 1.0, t_shaderUnifom.AO_distant / max(abs(position.z - depth), 1e-6));
        occlusion += step(samplePos.z + t_shaderUnifom.AO_bias, depth) * range * t_shaderUnifom.AO_strength;
    }
    return 1.0 - occlusion / 64.0;
}
