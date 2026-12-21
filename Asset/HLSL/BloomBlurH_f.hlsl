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

static const float weight[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    uint width, height;
    TU_colorBuffer.GetDimensions(width, height);
    float2 TU_winSize = float2(width, height);

    float dx = 1.0 / TU_winSize.x;
    float dy = 1.0 / TU_winSize.y;
    float3 accum = TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord).rgb * weight[0];
    for(int i = 1; i< 5; i ++)
    {
        accum += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(i * dx, 0.0)).rgb * weight[i];
        accum += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord - float2(i * dx, 0.0)).rgb * weight[i];
    }
    output.out_Color = float4(accum, 1.0);
    return output;
}
