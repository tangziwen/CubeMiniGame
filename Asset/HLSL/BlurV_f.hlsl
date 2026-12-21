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

static const int sampleNum = 4;

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    uint width, height;
    TU_colorBuffer.GetDimensions(width, height);
    float2 TU_winSize = float2(width, height);

    float dx = 1.0 / TU_winSize.x;
    float dy = 1.0 / TU_winSize.y;
    float accum = 0.0;
    for(int i = - sampleNum / 2; i< sampleNum / 2; i ++)
    {
        accum += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(0.0, i * dy)).r;
    }
    float result = accum / float(sampleNum);
    output.out_Color = (float4)(result);
    return output;
}
