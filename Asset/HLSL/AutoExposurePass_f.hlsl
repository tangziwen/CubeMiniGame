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
    return max(color.r * 0.3 + color.g* 0.59 + color.b * 0.11, 0.0);
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    uint width, height;
    TU_colorBuffer.GetDimensions(width, height);
    float2 TU_winSize = float2(width, height);
    float texelX = 1.0 / TU_winSize.x;
    float texelY = 1.0 / TU_winSize.y;
    float4 color = float4(0, 0, 0, 1.0);
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord);
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(texelX, 0));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(-texelX, 0));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(0, texelY));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(0, -texelY));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(texelX, texelY));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(texelX, -texelY));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(-texelX, -texelY));
    color += TU_colorBuffer.Sample(TU_colorBufferSampler, input.v_texcoord + float2(-texelX, texelY));
    color /= 9.0;
    output.out_Color = float4((float3)(getLuminace(color.rgb)), 1.0);
    return output;
}
