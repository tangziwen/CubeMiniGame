RWTexture2D<float4> inBuffer : register(u0);
RWTexture2D<float4> targetBuffer : register(u1);

[numthreads(16, 16, 1)]
void CSMain(uint3 threadID : SV_DispatchThreadID)
{
    float4 color = inBuffer[(int2)(threadID.xy)];
    float gray = color.r * 0.3 + color.g * 0.6 + color.b * 0.1;
    float4 resultColor = float4(0, 0, 0, 1.0);
    if(gray > 1.0)
    {
        resultColor = color;
    }
    targetBuffer[(int2)(threadID.xy)] = resultColor;
}
