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
Texture2D<float4> TU_SSAOBuffer : register(t2);
SamplerState TU_SSAOBufferSampler : register(s2);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 color = TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord);
    float4 ao = TU_SSAOBuffer.Sample(TU_SSAOBufferSampler, input.v_texcoord);
    output.out_Color = float4(color.xyz * ao.xyz, 1.0);
    return output;
}
