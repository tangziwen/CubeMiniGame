struct PSInput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float depth : SV_Depth;
    float4 out_Color : SV_Target0;
};

struct UniformBufferObjectMat
{
    float4 TU_color;
    float fog_near;
    float fog_far;
    float fog_height_min;
    float fog_height_max;
    float3 fog_color;
    float2 TU_winSize;
    float2 TU_jitterUV;
    float3 TU_camPos;
    float4x4 TU_ClipToHistory;
    float4 TU_HistoryInfo;
    float4 TU_camInfo;
    float4 TU_ProjInfo;
    float4 TU_RadiusInfo;
    float4 TU_TSAAResolveParams;
    float4 TU_TSAARejectionParams;
    int TU_TSAADebugMode;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);
Texture2D<float4> RT_oldTAA : register(t1);
SamplerState RT_oldTAASampler : register(s1);
Texture2D<float4> RT_CurrScene : register(t2);
SamplerState RT_CurrSceneSampler : register(s2);

Texture2D<float4> RT_depth : register(t3);
SamplerState RT_depthSampler : register(s3);

Texture2D<float4> RT_historyDepth : register(t4);
SamplerState RT_historyDepthSampler : register(s4);

int2 getFramebufferSize()
{
    return (int2)(t_shaderUnifom.TU_winSize);
}

int2 clampPixelCoord(int2 pixel)
{
    int2 maxPixel = getFramebufferSize() - (int2)(1);
    return clamp(pixel, (int2)(0), maxPixel);
}

float fetchDepthPixel(int2 pixel)
{
    return RT_depth.Load(int3(clampPixelCoord(pixel), 0)).r;
}

bool isValidDepth(float depth)
{
    return depth < 0.999999;
}

float2 neighborhoodDepthRange(float2 currTC)
{
    int2 pixel = (int2)(floor(currTC * t_shaderUnifom.TU_winSize));
    float2 depthRange = float2(1.0, 0.0);
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            float depth = fetchDepthPixel(pixel + int2(x, y));
            depthRange = float2(min(depthRange.x, depth), max(depthRange.y, depth));
        }
    }
    return depthRange;
}

float getViewDepth(float depthValue, float nearPlane, float farPlane)
{
    return nearPlane * farPlane / max(farPlane - depthValue * (farPlane - nearPlane), 0.000001);
}

float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}

float3 blendHistory(float3 current, float3 history, float motion, inout float currentWeight)
{
    current = clamp(current, 0.0, 65504.0);
    history = clamp(history, 0.0, 65504.0);
    float3 currentScale = 1.0 / (1.0 + current);
    float3 historyScale = 1.0 / (1.0 + history);
    float3 currentMapped = current * currentScale;
    float3 historyMapped = history * historyScale;
    float lumaDelta = abs(dot(currentMapped - historyMapped, float3(0.299, 0.587, 0.114)));
    float agreement = 1.0 - clamp(lumaDelta, 0.0, 1.0);
    currentWeight *= lerp(agreement * agreement, 1.0, motion);

    float3 linearWeight = currentWeight * currentScale / lerp(historyScale, currentScale, currentWeight);
    return history + (current - history) * linearWeight;
}

float3 RGB2YCoCg(float3 rgb)
{
    float R  = rgb.r; float G = rgb.g; float B = rgb.b;
    float T = 0.25*R + 0.25*B;
    float Y  = 0.5*G + T;
    float Cg = 0.5*G - T;
    float Co = 0.5*(R-B);
    return float3(Y, Cg, Co);
}

float3 YCoCg2RGB(float3 YCoCg)
{
    float Y  = YCoCg.x; float Cg = YCoCg.y; float Co = YCoCg.z;
    float t = Y - Cg;
    float R = t + Co;
    float G = Y + Cg;
    float B = t - Co;

    return float3(R, G, B);
}

void computeNeighborhoodAABB(float2 centerUV, float2 texelSize, float gamma, out float3 cMin, out float3 cMax)
{
    float3 m1 = (float3)(0.0);
    float3 m2 = (float3)(0.0);
    float3 hardMin = (float3)(1e5);
    float3 hardMax = (float3)(-1e5);

    for(int y = -1; y <= 1; y++)
    {
        for(int x = -1; x <= 1; x++)
        {
            float2 sampleTC = clamp(centerUV + float2(float(x), float(y)) * texelSize, 0.5 * texelSize, (float2)(1.0) - 0.5 * texelSize);
            float3 sampleYCoCg = RGB2YCoCg(RT_CurrScene.Sample(RT_CurrSceneSampler, sampleTC).rgb);
            m1 += sampleYCoCg;
            m2 += sampleYCoCg * sampleYCoCg;
            hardMin = min(hardMin, sampleYCoCg);
            hardMax = max(hardMax, sampleYCoCg);
        }
    }

    m1 /= 9.0;
    m2 /= 9.0;
    float3 sigma = sqrt(max(m2 - m1 * m1, (float3)(0.0)));

    cMin = max(hardMin, m1 - gamma * sigma);
    cMax = min(hardMax, m1 + gamma * sigma);
}

float3 clipHistoryToAabb(float3 historyYCoCg, float3 cMin, float3 cMax)
{
    float3 center = 0.5 * (cMin + cMax);
    float3 extent = 0.5 * (cMax - cMin) + (float3)(0.0001);
    float3 offset = historyYCoCg - center;
    float3 unit = offset / extent;
    float maxUnit = max(abs(unit.x), max(abs(unit.y), abs(unit.z)));
    if(maxUnit > 1.0)
    {
        return center + offset / maxUnit;
    }
    return historyYCoCg;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float baseHistoryWeight = t_shaderUnifom.TU_TSAAResolveParams.x;
    float minHistoryWeight = t_shaderUnifom.TU_TSAAResolveParams.y;
    float edgeDepthRangeThreshold = t_shaderUnifom.TU_TSAAResolveParams.z;
    float motionWeightScale = t_shaderUnifom.TU_TSAAResolveParams.w;
    float staticClipWidth = t_shaderUnifom.TU_TSAARejectionParams.x;
    float edgeHistoryWeight = t_shaderUnifom.TU_TSAARejectionParams.y;
    float relativeDepthTolerance = t_shaderUnifom.TU_TSAARejectionParams.z;
    float absoluteDepthTolerance = t_shaderUnifom.TU_TSAARejectionParams.w;
    int debugMode = t_shaderUnifom.TU_TSAADebugMode;

    float2 tc = getScreenCoord(input);
    float2 one_over_size = (float2)(1.0) / t_shaderUnifom.TU_winSize;

    float2 currTC = clamp(tc + t_shaderUnifom.TU_jitterUV, 0.5 * one_over_size, (float2)(1.0) - 0.5 * one_over_size);
    float4 currScene = RT_CurrScene.Sample(RT_CurrSceneSampler, currTC);
    float centerDepth = fetchDepthPixel((int2)(floor(currTC * t_shaderUnifom.TU_winSize)));
    bool stationary = t_shaderUnifom.TU_HistoryInfo.w > 0.5;
    float2 depths = neighborhoodDepthRange(currTC);
    float witnessDepth = stationary ? depths.x : centerDepth;
    bool hasSurface = isValidDepth(witnessDepth);
    float viewDepth = getViewDepth(witnessDepth, t_shaderUnifom.TU_camInfo.x, t_shaderUnifom.TU_camInfo.y);

    output.depth = hasSurface ? clamp(viewDepth / t_shaderUnifom.TU_camInfo.y, 0.0000001, 0.999999) : 0.0;
    if(t_shaderUnifom.TU_HistoryInfo.z < 0.5 || (!hasSurface && !stationary))
    {
        output.out_Color = float4(currScene.rgb, 1.0);
        return output;
    }

    float4 historyClip = float4(tc * 2.0 - 1.0, witnessDepth, 1.0);
    if (!stationary) historyClip = mul(t_shaderUnifom.TU_ClipToHistory, historyClip);
    if (!stationary && (historyClip.w <= 0.0 || historyClip.z < 0.0 || historyClip.z >= historyClip.w))
    {
        output.out_Color = float4(currScene.rgb, 1.0);
        return output;
    }
    float3 historyNDC = historyClip.xyz / historyClip.w;
    float2 lastUV = historyNDC.xy * 0.5 + 0.5;
    if (any(lastUV < (float2)(0.0)) || any(lastUV > (float2)(1.0)))
    {
        output.out_Color = float4(currScene.rgb, 1.0);
        return output;
    }

    float2 historyUV = clamp(lastUV, 0.5 * one_over_size, (float2)(1.0) - 0.5 * one_over_size);
    float expectedHistoryDepth = getViewDepth(historyNDC.z, t_shaderUnifom.TU_HistoryInfo.x, t_shaderUnifom.TU_HistoryInfo.y);
    int2 historyPixel = clampPixelCoord((int2)(floor(historyUV * t_shaderUnifom.TU_winSize)));
    float storedHistoryDepth = RT_historyDepth.Load(int3(historyPixel, 0)).r;
    float historyViewDepth = storedHistoryDepth * t_shaderUnifom.TU_HistoryInfo.y;
    float depthTolerance = max(absoluteDepthTolerance, relativeDepthTolerance * expectedHistoryDepth);
    bool historyRejected = hasSurface
        ? storedHistoryDepth <= 0.0 || storedHistoryDepth >= 1.0 || abs(historyViewDepth - expectedHistoryDepth) > depthTolerance
        : storedHistoryDepth != 0.0;

    float depth = depths.x;
    float depthRange = depths.y - depths.x;
    float currentWeight = 1.0;
    float3 finalColor = currScene.rgb;
    if (!historyRejected)
    {
        float motionPixels = length((lastUV - tc) * t_shaderUnifom.TU_winSize);
        float4 closestClip = mul(t_shaderUnifom.TU_ClipToHistory, float4(tc * 2.0 - 1.0, depth, 1.0));
        if (!stationary && closestClip.w > 0.0)
        {
            float2 closestUV = (closestClip.xy / closestClip.w) * 0.5 + 0.5;
            motionPixels = max(motionPixels, length((closestUV - tc) * t_shaderUnifom.TU_winSize));
        }
        float motion = clamp(motionPixels * motionWeightScale, 0.0, 1.0);
        float3 cMin, cMax;
        computeNeighborhoodAABB(currTC, one_over_size, lerp(staticClipWidth, 1.0, motion), cMin, cMax);
        float3 history = RGB2YCoCg(RT_oldTAA.Sample(RT_oldTAASampler, historyUV).rgb);
        float3 clippedHistory = YCoCg2RGB(clipHistoryToAabb(history, cMin, cMax));

        float edge = smoothstep(edgeDepthRangeThreshold, edgeDepthRangeThreshold * 3.0, depthRange);
        float historyWeightAtEdge = lerp(baseHistoryWeight, edgeHistoryWeight, edge * motion);
        currentWeight = 1.0 - lerp(historyWeightAtEdge, minHistoryWeight, motion);
        finalColor = blendHistory(currScene.rgb, clippedHistory, motion, currentWeight);
    }
    float historyWeight = 1.0 - currentWeight;
    if(debugMode == 0)
    {
        output.out_Color = float4(finalColor, 1.0);
    }
    else if(debugMode == 1)
    {
        output.out_Color = float4((float3)(historyWeight), 1.0);
    }
    else if(debugMode == 2)
    {
        float edgeSignal = clamp(depthRange / edgeDepthRangeThreshold, 0.0, 1.0);
        float3 debugColor = float3(0.0, historyWeight, edgeSignal);
        if(historyRejected)
        {
            debugColor = float3(1.0, 0.0, edgeSignal);
        }
        output.out_Color = float4(debugColor, 1.0);
    }
    else if(debugMode == 3)
    {
        output.out_Color = float4((float3)(1.0 - depth), 1.0);
    }
    else
    {
        output.out_Color = float4(finalColor, 1.0);
    }
    return output;
}
