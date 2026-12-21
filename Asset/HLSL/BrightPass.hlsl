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
    float4 color = inBuffer[InPixelPos];
    float gray = color.r * 0.3 + color.g * 0.6 + color.b * 0.1;
    float4 resultColor = float4(0, 0, 0, 1.0);
    if(gray > 1.0)
    {
        resultColor = color;
    }
    targetBuffer[(int2)(threadID.xy)] = resultColor;
}
