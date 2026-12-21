struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 OUTColor : SV_Target0;
};

struct UniformBufferObjectMat
{
    float4 TU_color;
    float2 TU_winSize;
    float4x4 TU_viewProjectInverted;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);
Texture2D<float4> TU_colorBuffer : register(t1);
SamplerState TU_colorBufferSampler : register(s1);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float FXAA_REDUCE_MIN = (1.0/ 128.0);
    float FXAA_REDUCE_MUL = (1.0 / 8.0);
    float FXAA_SPAN_MAX =  8.0;

    float val = 1.0;
    float2 SCREEN_UV = input.v_texcoord;
    float2 inverseVP = float2(1.0 / t_shaderUnifom.TU_winSize.x, 1.0 / t_shaderUnifom.TU_winSize.y);
    float3 rgbNW = TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + (float2(-val, -val) * inverseVP)).xyz;
    float3 rgbNE = TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + (float2(val, -val) * inverseVP)).xyz;
    float3 rgbSW = TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + (float2(-val, val) * inverseVP)).xyz;
    float3 rgbSE = TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + (float2(val, val) * inverseVP)).xyz;
    float3 rgbM  = TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV).xyz;
    float3 luma  = float3(0.299, 0.587, 0.114);
    float lumaNW = dot(rgbNW, luma);
    float lumaNE = dot(rgbNE, luma);
    float lumaSW = dot(rgbSW, luma);
    float lumaSE = dot(rgbSE, luma);
    float lumaM  = dot(rgbM,  luma);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

    float2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));
    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) *
        (0.25 * FXAA_REDUCE_MUL), FXAA_REDUCE_MIN);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = min(float2(FXAA_SPAN_MAX, FXAA_SPAN_MAX),
        max(float2(-FXAA_SPAN_MAX, -FXAA_SPAN_MAX),
        dir * rcpDirMin)) * inverseVP;

    float3 rgbA = (1.0/2.0) * (
        TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + dir * (1.0/3.0 - 0.5)).xyz +
        TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + dir * (2.0/3.0 - 0.5)).xyz);
    float3 rgbB = rgbA * (1.0/2.0) + (1.0/4.0) * (
        TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + dir * (0.0/3.0 - 0.5)).xyz +
        TU_colorBuffer.Sample(TU_colorBufferSampler, SCREEN_UV + dir * (3.0/3.0 - 0.5)).xyz);

    float lumaB = dot(rgbB, luma);
    if ((lumaB < lumaMin) || (lumaB > lumaMax)){
        output.OUTColor.rgb = rgbA;
    }else{
        output.OUTColor.rgb = rgbB;
    }
    output.OUTColor.a = 1.0;
    return output;
}
