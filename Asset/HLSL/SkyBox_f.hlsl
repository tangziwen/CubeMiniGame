TextureCube<float4> DiffuseMap : register(t1);
SamplerState DiffuseMapSampler : register(s1);
Texture2D<float4> TU_Depth : register(t2);
SamplerState TU_DepthSampler : register(s2);

float4 PSMain(float4 position : SV_Position, float3 direction : TEXCOORD2) : SV_Target0
{
    if (TU_Depth.Load(int3(position.xy, 0)).r < 1.0 - 1e-6) discard;
    return DiffuseMap.Sample(DiffuseMapSampler, direction);
}
