struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

struct UniformBufferObjectMat
{
    float2 TU_winSize;
    float TU_outlineWidth;
    float TU_depthEpsilon;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

Texture2D<float4> RT_sceneColor : register(t1);
SamplerState RT_sceneColorSampler : register(s1);
Texture2D<float4> RT_outlineMask : register(t2);
SamplerState RT_outlineMaskSampler : register(s2);
Texture2D<float4> RT_outlineDepth : register(t3);
SamplerState RT_outlineDepthSampler : register(s3);
Texture2D<float4> RT_sceneDepth : register(t4);
SamplerState RT_sceneDepthSampler : register(s4);

bool isVisibleOutlineSample(float2 uv)
{
    float4 mask = RT_outlineMask.Sample(RT_outlineMaskSampler, uv);
    if(mask.a <= 0.001)
    {
        return false;
    }

    float outlineDepth = RT_outlineDepth.Sample(RT_outlineDepthSampler, uv).r;
    float sceneDepth = RT_sceneDepth.Sample(RT_sceneDepthSampler, uv).r;
    return outlineDepth <= sceneDepth + t_shaderUnifom.TU_depthEpsilon;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 sceneColor = RT_sceneColor.Sample(RT_sceneColorSampler, input.v_texcoord);
    float4 centerMask = RT_outlineMask.Sample(RT_outlineMaskSampler, input.v_texcoord);
    if(centerMask.a > 0.001)
    {
        output.out_Color = sceneColor;
        return output;
    }

    float2 texel = 1.0 / t_shaderUnifom.TU_winSize;
    int radius = int(clamp(t_shaderUnifom.TU_outlineWidth, 1.0, 4.0));
    float4 outlineColor = (float4)(0.0);
    bool hasOutline = false;

    for(int y = -4; y <= 4; ++y)
    {
        for(int x = -4; x <= 4; ++x)
        {
            if(abs(x) > radius || abs(y) > radius)
            {
                continue;
            }
            if(x == 0 && y == 0)
            {
                continue;
            }

            float2 sampleUv = input.v_texcoord + float2(x, y) * texel;
            if(sampleUv.x < 0.0 || sampleUv.y < 0.0 || sampleUv.x > 1.0 || sampleUv.y > 1.0)
            {
                continue;
            }
            if(isVisibleOutlineSample(sampleUv))
            {
                outlineColor = RT_outlineMask.Sample(RT_outlineMaskSampler, sampleUv);
                hasOutline = true;
            }
        }
    }

    output.out_Color = hasOutline ? float4(outlineColor.rgb, 1.0) : sceneColor;
    return output;
}
