RWTexture2D<half4> inBuffer : register(u1);
RWTexture2D<half4> targetBuffer : register(u2);

struct UniformBufferObjectMat
{
    float2 TU_InSize;
    float2 TU_OutSize;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);
static const float weight[5] = { 0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216 };
[numthreads(16, 16, 1)]
void CSMain(uint3 threadID : SV_DispatchThreadID)
{
    uint targetWidth, targetHeight;
    targetBuffer.GetDimensions(targetWidth, targetHeight);
    if(any((int2)(threadID.xy) >= int2(targetWidth, targetHeight)))
    {
        return;
    }
    float2 UV = float2(threadID.x / t_shaderUnifom.TU_OutSize.x, threadID.y / t_shaderUnifom.TU_OutSize.y);
    int2 InPixelPos = int2(UV.x * t_shaderUnifom.TU_InSize.x, UV.y * t_shaderUnifom.TU_InSize.y);
    int2 maxInputPixel = (int2)(t_shaderUnifom.TU_InSize) - (int2)(1);
    float3 accum = inBuffer[InPixelPos].rgb * weight[0];
    for(int i = 1; i< 5; i ++)
    {
        accum += inBuffer[clamp(InPixelPos + int2(0, i), (int2)(0), maxInputPixel)].rgb * weight[i];
        accum += inBuffer[clamp(InPixelPos - int2(0, i), (int2)(0), maxInputPixel)].rgb * weight[i];
    }
    targetBuffer[(int2)(threadID.xy)] = float4(accum, 1.0);
}
