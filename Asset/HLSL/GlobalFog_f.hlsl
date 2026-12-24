struct PSInput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

struct UniformBufferObjectMat
{
    float fog_near;
    float fog_half_distance;
    float fog_base_height;
    float fog_half_height;
    float3 fog_color;
    float3 TU_camPos;
    float4 TU_fogView; // Forward vector and distance to the fog reference plane.
    float4x4 TU_viewProjectInverted;
    float3 TU_sunDirection;
    float4 TU_camInfo;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);
Texture2D<float4> RT_depth : register(t5);

// Average density along a straight segment. Density is constant below the base
// and halves with every fog_half_height above it. Integrate both parts exactly.
float averageDensity(float startY, float endY)
{
    float2 h = (float2(startY, endY) - t_shaderUnifom.fog_base_height) / max(t_shaderUnifom.fog_half_height, 0.001);
    float low = min(h.x, h.y);
    float high = max(h.x, h.y);
    float span = high - low;
    if (span < 0.001)
        return exp2(-max(0.0, (low + high) * 0.5));

    float below = min(high, 0.0) - min(low, 0.0);
    float above = (exp2(-max(low, 0.0)) - exp2(-max(high, 0.0))) / log(2.0);
    return saturate((below + above) / span);
}

PSOutput PSMain(PSInput input)
{
    // The Vulkan depth buffer already contains clip z/w in [0, 1].
    float depth = RT_depth.Load(int3(input.position.xy, 0)).r;
    float4 clip = float4(input.v_texcoord * 2.0 - 1.0, depth, 1.0);
    float4 world = mul(t_shaderUnifom.TU_viewProjectInverted, clip);
    float3 pos = world.xyz / max(world.w, 1e-6);
    float3 ray = pos - t_shaderUnifom.TU_camPos;
    float rayLength = max(length(ray), 1e-5);

    // Clip each ray to the focus plane before applying the clear distance.
    // A zero offset gives the full eye ray, including at the edges of the view.
    float viewDepth = max(dot(ray, t_shaderUnifom.TU_fogView.xyz), 1e-5);
    float fraction = saturate(1.0 - t_shaderUnifom.TU_fogView.w / viewDepth);
    float fogLength = max(0.0, rayLength * fraction - t_shaderUnifom.fog_near);
    float startY = pos.y - ray.y * (fogLength / rayLength);
    float opticalLength = fogLength * averageDensity(startY, pos.y);
    float transmittance = exp2(-opticalLength / max(t_shaderUnifom.fog_half_distance, 0.001));

    // Fade the last depth bins into the horizon before the far clip.
    // The sky has its own scattering above the horizon.
    float farFade = smoothstep(0.88, 0.995, viewDepth / max(t_shaderUnifom.TU_camInfo.y, 0.001));
    float opacity = 1.0 - transmittance * (1.0 - farFade);
    if (depth >= 1.0)
        opacity *= 1.0 - smoothstep(0.0, 0.3, ray.y / rayLength);

    float daylight = smoothstep(-0.1, 0.4, -t_shaderUnifom.TU_sunDirection.y);
    float3 fogColor = t_shaderUnifom.fog_color * lerp(float3(0.025, 0.035, 0.055), 1.0, daylight);
    PSOutput output;
    output.out_Color = float4(fogColor, opacity);
    return output;
}
