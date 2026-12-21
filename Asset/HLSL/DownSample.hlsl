RWTexture2D<half4> inBuffer : register(u1);
RWTexture2D<half4> targetBuffer : register(u2);

struct UniformBufferObjectMat
{
    float2 TU_InSize;
    float2 TU_OutSize;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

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
    float4 color = (float4)(0);
    color += inBuffer[clamp(InPixelPos + int2(1, 0), (int2)(0), maxInputPixel)];
    color += inBuffer[clamp(InPixelPos + int2(-1, 0), (int2)(0), maxInputPixel)];
    color += inBuffer[clamp(InPixelPos + int2(0, 1), (int2)(0), maxInputPixel)];
    color += inBuffer[clamp(InPixelPos + int2(0, -1), (int2)(0), maxInputPixel)];
    targetBuffer[(int2)(threadID.xy)] = color / 4.0;
}
