struct PSInput
{
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

Texture2D<float4> TU_colorBuffer : register(t1);
SamplerState TU_colorBufferSampler : register(s1);

float getLuminace(float3 color)
{
    return color.r * 0.3 + color.g* 0.59 + color.b * 0.11;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 color = TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord);
    float3 resultColor = (float3)(0.0);
    if(getLuminace(color.rgb) > 1.0)
    {
        resultColor = color.rgb;
    }
    output.out_Color = float4(resultColor.rgb, 1.0);
    return output;
}
