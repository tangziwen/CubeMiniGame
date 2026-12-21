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

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    output.out_Color = TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord);
    return output;
}
