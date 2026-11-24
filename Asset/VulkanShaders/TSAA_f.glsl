
layout(location = 0) out vec4 out_Color;
layout(location = 0) in vec4 fragColor;
layout(location = 1) in vec2 v_texcoord;
layout(set = 0, binding = 0) uniform UniformBufferObjectMat 
{
	vec4 TU_color;
	float fog_near;
	float fog_far;
	float fog_height_min;
	float fog_height_max;
	vec3 fog_color;
	vec2 TU_winSize;
	vec2 TU_jitterUV;
	vec3 TU_camPos;
	mat4 TU_ClipToHistory;
	vec4 TU_HistoryInfo;// previous near/far, history valid, stationary camera
	vec4 TU_camInfo;
	vec4 TU_ProjInfo;
	vec4 TU_RadiusInfo;// radius, radius*radius, radiusToscreen
	vec4 TU_TSAAResolveParams;
	vec4 TU_TSAARejectionParams;
	int TU_TSAADebugMode;
} t_shaderUnifom;
layout(set = 0, binding = 1) uniform sampler2D RT_oldTAA;
layout(set = 0, binding = 2) uniform sampler2D RT_CurrScene;
// Engine Vulkan depth is 0 near and 1 far; clear/background depth is 1, and LESS
// makes smaller valid depth closer. The depth sampler may be linear/repeat, so
// edge-safe reprojection uses the integer fetch helpers below.
layout(set = 0, binding = 3) uniform sampler2D RT_depth;
// The TSAA depth attachment stores positive view distance divided by that frame's far plane.
layout(set = 0, binding = 4) uniform sampler2D RT_historyDepth;

ivec2 getFramebufferSize()
{
	return ivec2(t_shaderUnifom.TU_winSize);
}

ivec2 clampPixelCoord(ivec2 pixel)
{
	ivec2 maxPixel = getFramebufferSize() - ivec2(1);
	return clamp(pixel, ivec2(0), maxPixel);
}

float fetchDepthPixel(ivec2 pixel)
{
	return texelFetch(RT_depth, clampPixelCoord(pixel), 0).r;
}

bool isValidDepth(float depth)
{
	return depth < 0.999999;
}

// The nearest surface is a stable depth witness for subpixel coverage at a static silhouette.
vec2 neighborhoodDepthRange(vec2 currTC)
{
	ivec2 pixel = ivec2(floor(currTC * t_shaderUnifom.TU_winSize));
	vec2 depthRange = vec2(1.0, 0.0);
	for (int y = -1; y <= 1; ++y)
	{
		for (int x = -1; x <= 1; ++x)
		{
			float depth = fetchDepthPixel(pixel + ivec2(x, y));
			depthRange = vec2(min(depthRange.x, depth), max(depthRange.y, depth));
		}
	}
	return depthRange;
}

float getViewDepth(float depthValue, float nearPlane, float farPlane)
{
	return nearPlane * farPlane / max(farPlane - depthValue * (farPlane - nearPlane), 0.000001);
}

vec2 getScreenCoord()
{
	vec2 tmp = gl_FragCoord.xy;
	tmp /= t_shaderUnifom.TU_winSize;
	return tmp;
}

// Blend in Reinhard space. Keeping 1/(1+rgb) avoids loss of precision when
// expanding bright values back to linear HDR.
vec3 blendHistory(vec3 current, vec3 history, float motion, inout float currentWeight)
{
	current = clamp(current, 0.0, 65504.0);
	history = clamp(history, 0.0, 65504.0);
	vec3 currentScale = 1.0 / (1.0 + current);
	vec3 historyScale = 1.0 / (1.0 + history);
	vec3 currentMapped = current * currentScale;
	vec3 historyMapped = history * historyScale;
	float lumaDelta = abs(dot(currentMapped - historyMapped, vec3(0.299, 0.587, 0.114)));
	float agreement = 1.0 - clamp(lumaDelta, 0.0, 1.0);
	currentWeight *= mix(agreement * agreement, 1.0, motion);
	// Rearranged inverse Reinhard blend preserves identical FP16 inputs exactly.
	vec3 linearWeight = currentWeight * currentScale / mix(historyScale, currentScale, currentWeight);
	return history + (current - history) * linearWeight;
}

vec3 RGB2YCoCg(vec3 rgb)
{
	float R  = rgb.r; float G = rgb.g; float B = rgb.b;
	float T = 0.25*R + 0.25*B;
	float Y  = 0.5*G + T;
	float Cg = 0.5*G - T;
	float Co = 0.5*(R-B);
	return vec3(Y, Cg, Co);
}

vec3 YCoCg2RGB(vec3 YCoCg)
{
	float Y  = YCoCg.x; float Cg = YCoCg.y; float Co = YCoCg.z;
	float t = Y - Cg;
	float R = t + Co;
	float G = Y + Cg;
	float B = t - Co;

	return vec3(R, G, B);
}

void computeNeighborhoodAABB(vec2 centerUV, vec2 texelSize, float gamma, out vec3 cMin, out vec3 cMax)
{
	vec3 m1 = vec3(0.0);
	vec3 m2 = vec3(0.0);
	vec3 hardMin = vec3(1e5);
	vec3 hardMax = vec3(-1e5);

	for(int y = -1; y <= 1; y++)
	{
		for(int x = -1; x <= 1; x++)
		{
			vec2 sampleTC = clamp(centerUV + vec2(float(x), float(y)) * texelSize, 0.5 * texelSize, vec2(1.0) - 0.5 * texelSize);
			vec3 sampleYCoCg = RGB2YCoCg(texture(RT_CurrScene, sampleTC).rgb);
			m1 += sampleYCoCg;
			m2 += sampleYCoCg * sampleYCoCg;
			hardMin = min(hardMin, sampleYCoCg);
			hardMax = max(hardMax, sampleYCoCg);
		}
	}

	m1 /= 9.0;
	m2 /= 9.0;
	vec3 sigma = sqrt(max(m2 - m1 * m1, vec3(0.0)));

	cMin = max(hardMin, m1 - gamma * sigma);
	cMax = min(hardMax, m1 + gamma * sigma);
}

vec3 clipHistoryToAabb(vec3 historyYCoCg, vec3 cMin, vec3 cMax)
{
	vec3 center = 0.5 * (cMin + cMax);
	vec3 extent = 0.5 * (cMax - cMin) + vec3(0.0001);
	vec3 offset = historyYCoCg - center;
	vec3 unit = offset / extent;
	float maxUnit = max(abs(unit.x), max(abs(unit.y), abs(unit.z)));
	if(maxUnit > 1.0)
	{
		return center + offset / maxUnit;
	}
	return historyYCoCg;
}

void main() 
{
	float baseHistoryWeight = t_shaderUnifom.TU_TSAAResolveParams.x;
	float minHistoryWeight = t_shaderUnifom.TU_TSAAResolveParams.y;
	float edgeDepthRangeThreshold = t_shaderUnifom.TU_TSAAResolveParams.z;
	float motionWeightScale = t_shaderUnifom.TU_TSAAResolveParams.w;
	float staticClipWidth = t_shaderUnifom.TU_TSAARejectionParams.x;
	float edgeHistoryWeight = t_shaderUnifom.TU_TSAARejectionParams.y;
	float relativeDepthTolerance = t_shaderUnifom.TU_TSAARejectionParams.z;
	float absoluteDepthTolerance = t_shaderUnifom.TU_TSAARejectionParams.w;
	int debugMode = t_shaderUnifom.TU_TSAADebugMode;

	vec2 tc = getScreenCoord();
	vec2 one_over_size = vec2(1.0) / t_shaderUnifom.TU_winSize;
	// Current color/depth use jittered UV; the history transform consumes unjittered clip coordinates.
	vec2 currTC = clamp(tc + t_shaderUnifom.TU_jitterUV, 0.5 * one_over_size, vec2(1.0) - 0.5 * one_over_size);
	vec4 currScene = texture(RT_CurrScene, currTC);
	float centerDepth = fetchDepthPixel(ivec2(floor(currTC * t_shaderUnifom.TU_winSize)));
	bool stationary = t_shaderUnifom.TU_HistoryInfo.w > 0.5;
	vec2 depths = neighborhoodDepthRange(currTC);
	float witnessDepth = stationary ? depths.x : centerDepth;
	bool hasSurface = isValidDepth(witnessDepth);
	float viewDepth = getViewDepth(witnessDepth, t_shaderUnifom.TU_camInfo.x, t_shaderUnifom.TU_camInfo.y);
	// Zero marks background; all written depths stay below the clear value for the LESS depth test.
	gl_FragDepth = hasSurface ? clamp(viewDepth / t_shaderUnifom.TU_camInfo.y, 0.0000001, 0.999999) : 0.0;
	if(t_shaderUnifom.TU_HistoryInfo.z < 0.5 || (!hasSurface && !stationary))
	{
		out_Color = vec4(currScene.rgb, 1.0);
		return;
	}

	// A stationary pixel always reprojects to itself, including uncovered sky.
	vec4 historyClip = vec4(tc * 2.0 - 1.0, witnessDepth, 1.0);
	if (!stationary) historyClip = t_shaderUnifom.TU_ClipToHistory * historyClip;
	if (!stationary && (historyClip.w <= 0.0 || historyClip.z < 0.0 || historyClip.z >= historyClip.w))
	{
		out_Color = vec4(currScene.rgb, 1.0);
		return;
	}
	vec3 historyNDC = historyClip.xyz / historyClip.w;
	vec2 lastUV = historyNDC.xy * 0.5 + 0.5;
	if (any(lessThan(lastUV, vec2(0.0))) || any(greaterThan(lastUV, vec2(1.0))))
	{
		out_Color = vec4(currScene.rgb, 1.0);
		return;
	}

	vec2 historyUV = clamp(lastUV, 0.5 * one_over_size, vec2(1.0) - 0.5 * one_over_size);
	float expectedHistoryDepth = getViewDepth(historyNDC.z, t_shaderUnifom.TU_HistoryInfo.x, t_shaderUnifom.TU_HistoryInfo.y);
	ivec2 historyPixel = clampPixelCoord(ivec2(floor(historyUV * t_shaderUnifom.TU_winSize)));
	float storedHistoryDepth = texelFetch(RT_historyDepth, historyPixel, 0).r;
	float historyViewDepth = storedHistoryDepth * t_shaderUnifom.TU_HistoryInfo.y;
	float depthTolerance = max(absoluteDepthTolerance, relativeDepthTolerance * expectedHistoryDepth);
	bool historyRejected = hasSurface
		? storedHistoryDepth <= 0.0 || storedHistoryDepth >= 1.0 || abs(historyViewDepth - expectedHistoryDepth) > depthTolerance
		: storedHistoryDepth != 0.0;

	float depth = depths.x;
	float depthRange = depths.y - depths.x;
	float currentWeight = 1.0;
	vec3 finalColor = currScene.rgb;
	if (!historyRejected)
	{
		float motionPixels = length((lastUV - tc) * t_shaderUnifom.TU_winSize);
		vec4 closestClip = t_shaderUnifom.TU_ClipToHistory * vec4(tc * 2.0 - 1.0, depth, 1.0);
		if (!stationary && closestClip.w > 0.0)
		{
			vec2 closestUV = (closestClip.xy / closestClip.w) * 0.5 + 0.5;
			motionPixels = max(motionPixels, length((closestUV - tc) * t_shaderUnifom.TU_winSize));
		}
		float motion = clamp(motionPixels * motionWeightScale, 0.0, 1.0);
		vec3 cMin, cMax;
		computeNeighborhoodAABB(currTC, one_over_size, mix(staticClipWidth, 1.0, motion), cMin, cMax);
		vec3 history = RGB2YCoCg(texture(RT_oldTAA, historyUV).rgb);
		vec3 clippedHistory = YCoCg2RGB(clipHistoryToAabb(history, cMin, cMax));

		float edge = smoothstep(edgeDepthRangeThreshold, edgeDepthRangeThreshold * 3.0, depthRange);
		float historyWeightAtEdge = mix(baseHistoryWeight, edgeHistoryWeight, edge * motion);
		currentWeight = 1.0 - mix(historyWeightAtEdge, minHistoryWeight, motion);
		finalColor = blendHistory(currScene.rgb, clippedHistory, motion, currentWeight);
	}
	float historyWeight = 1.0 - currentWeight;
	if(debugMode == 0)
	{
		out_Color = vec4(finalColor, 1.0);
	}
	else if(debugMode == 1)
	{
		out_Color = vec4(vec3(historyWeight), 1.0);
	}
	else if(debugMode == 2)
	{
		float edgeSignal = clamp(depthRange / edgeDepthRangeThreshold, 0.0, 1.0);
		vec3 debugColor = vec3(0.0, historyWeight, edgeSignal);
		if(historyRejected)
		{
			debugColor = vec3(1.0, 0.0, edgeSignal);
		}
		out_Color = vec4(debugColor, 1.0);
	}
	else if(debugMode == 3)
	{
		out_Color = vec4(vec3(1.0 - depth), 1.0);
	}
	else
	{
		out_Color = vec4(finalColor, 1.0);
	}
}
