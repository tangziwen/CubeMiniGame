struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float4 v_fragOverLayColor : TEXCOORD2;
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
    float4 color = SpriteTexture.Sample(SpriteTextureSampler, input.v_texcoord) * input.fragColor;
  output.out_Color = float4(lerp(color.rgb, input.v_fragOverLayColor.rgb, input.v_fragOverLayColor.a).rgb, color.a);
    return output;
}
