struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

Texture2D<float4> SpriteTexture : register(t1);
SamplerState SpriteTextureSampler : register(s1);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    output.out_Color = float4(input.fragColor.rgb, SpriteTexture.Sample(SpriteTextureSampler, input.v_texcoord).r * input.fragColor.a);
    return output;
}
