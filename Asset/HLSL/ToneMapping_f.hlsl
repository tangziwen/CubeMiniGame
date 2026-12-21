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
Texture2D<float4> TU_AverageLuminance : register(t2);
SamplerState TU_AverageLuminanceSampler : register(s2);

float3 ACES_Knarkowicz( float3 x )
{
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float s = 0.14;
    return (x*(a*x+b))/(x*(c*x+d)+s);
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float gamma = 2.2;
    float4 color = TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord);
    float averageLuminace = TU_AverageLuminance.Sample(TU_AverageLuminanceSampler, float2(0.5, 0.5)).r;
    float exposure = 0.18 / averageLuminace;
    float3 hdrColor = color.xyz;

    float3 result = ACES_Knarkowicz(hdrColor);

    result = pow(result, (float3)(1.0 / gamma));
    output.out_Color = float4(result, 1.0);
    return output;
}
