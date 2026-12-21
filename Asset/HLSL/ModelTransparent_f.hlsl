Texture2D<float4> SpriteTexture : register(t1);
SamplerState SpriteTextureSampler : register(s1);

float4 PSMain(float4 color : TEXCOORD0, float2 uv : TEXCOORD1) : SV_Target0
{
    return SpriteTexture.Sample(SpriteTextureSampler, uv) * color;
}
