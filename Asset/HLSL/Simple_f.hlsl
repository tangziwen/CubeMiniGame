Texture2D<float4> MainTexture : register(t1);
SamplerState MainTextureSampler : register(s1);

float4 PSMain(float4 color : TEXCOORD0, float2 uv : TEXCOORD1) : SV_Target0
{
    return MainTexture.Sample(MainTextureSampler, uv) * color;
}
