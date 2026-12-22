// origin.xyz is the minimum world cell; only the persistent surface wraps.
// The distance transform works in logical coordinates, never across the volume seam.
struct Frame
{
    float4x4 vp, inverseVP, previousVP;
    float4x4 lightVP[3];
    float4 origin, previousOrigin, grid, screen;
    float4 camera, sunDirection, sunColor, debug;
    float4 lightPosition[8], lightColor[8];
    float4 ibl;
    float4 trace;    // Distance (m), step budget, history weight, normal bias (cells).
    float4 sampling; // Rays per half-resolution pixel, edge fade (m).
};
ConstantBuffer<Frame> frame : register(b0);
Texture2D<float> depth : register(t1);
Texture2D<float4> albedo : register(t2);
Texture2D<float4> normals : register(t3);
Texture2D<float4> material : register(t4);
Texture2D<float> shadows[3] : register(t5);
RWTexture3D<uint> surface : register(u6);
RWTexture3D<uint> scratch : register(u7);
RWTexture3D<uint> field : register(u8);
RWTexture2D<half4> previous : register(u9);
RWTexture2D<half4> indirect : register(u10);
RWTexture2D<half4> scene : register(u11);
Texture2D<float4> environmentMap : register(t12);
SamplerState environmentMapSampler : register(s12);
Texture2D<float4> occlusion : register(t13);

static const uint EMPTY = 0xffffffffu;
static const int BAND = 4;
static const float INV_PI = 0.318309886;

float3 worldPosition(int2 pixel, float z)
{
    float2 ndc = (pixel + 0.5) * 2.0 / frame.screen.xy - 1;
    float4 p = mul(frame.inverseVP, float4(ndc, z, 1));
    return p.xyz / p.w;
}

float3 worldCenter(int3 cell)
{
    return (cell + frame.origin.xyz + 0.5) * frame.grid.w;
}

bool inside(int3 cell)
{
    return all(cell >= 0) && all(cell < int3(frame.grid.xyz));
}

int3 address(int3 cell)
{
    int3 dims = int3(frame.grid.xyz);
    int3 offset = int3(frame.origin.xyz) % dims;
    return (cell + offset + dims) % dims;
}

float2 octFold(float2 p)
{
    return (1 - abs(p.yx)) * float2(p.x < 0 ? -1 : 1, p.y < 0 ? -1 : 1);
}

// Six bits per sqrt-encoded diffuse channel and seven per octahedral normal component.
uint packSurface(float3 color, float3 n)
{
    uint3 rgb = uint3(round(sqrt(saturate(color)) * 63));
    n /= dot(abs(n), 1.0.xxx);
    float2 oct = n.z < 0 ? octFold(n.xy) : n.xy;
    uint2 q = uint2(round(saturate(oct * 0.5 + 0.5) * 127));
    return max(1u, rgb.x | (rgb.y << 6) | (rgb.z << 12) | (q.x << 18) | (q.y << 25));
}

float3 unpackNormal(uint s)
{
    float2 oct = float2((s >> 18) & 127, s >> 25) * (2.0 / 127) - 1;
    float3 n = float3(oct, 1 - abs(oct.x) - abs(oct.y));
    if (n.z < 0) n.xy = octFold(n.xy);
    return normalize(n);
}

float3 unpackColor(uint s)
{
    float3 c = float3(s & 63, (s >> 6) & 63, (s >> 12) & 63) / 63;
    return c * c;
}

[numthreads(8,4,8)]
void ClearKeys(uint3 id : SV_DispatchThreadID)
{
    if (inside(id)) scratch[id] = EMPTY;
}

[numthreads(8,8,1)]
void Inject(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= uint2(frame.screen.xy))) return;
    float z = depth[id.xy];
    if (z >= 1) return;
    float3 p = worldPosition(id.xy, z) / frame.grid.w - frame.origin.xyz;
    int3 cell = int3(floor(p));
    if (!inside(cell)) return;
    // One deterministic winner per voxel, closest to its center. Up to 2^26 pixels.
    float3 delta = p - (cell + 0.5);
    uint rank = uint(min(62.0, dot(delta, delta) * 83));
    uint index = id.y * uint(frame.screen.x) + id.x;
    InterlockedMin(scratch[cell], (rank << 26) | index);
}

[numthreads(8,4,8)]
void Resolve(uint3 id : SV_DispatchThreadID)
{
    if (!inside(id)) return;
    int3 cell = int3(id);
    int3 dst = address(cell);
    uint key = scratch[cell];
    if (key != EMPTY)
    {
        uint index = key & 0x03ffffff;
        uint2 p = uint2(index % uint(frame.screen.x), index / uint(frame.screen.x));
        float3 n = normals[p].xyz;
        float3 diffuse = albedo[p].rgb * (1 - material[p].y);
        surface[dst] = dot(n, n) > 0.1 ? packSurface(diffuse, n) : 0;
        return;
    }
    if (frame.origin.w > 0 || !inside(cell + int3(frame.origin.xyz - frame.previousOrigin.xyz)))
    {
        surface[dst] = 0;
        return;
    }
    if (surface[dst] == 0) return;
    // Erase only if the current view proves that the old surface is in free space.
    float3 center = worldCenter(cell);
    float4 clip = mul(frame.vp, float4(center, 1));
    if (clip.w <= 0 || clip.z < 0 || clip.z >= clip.w || any(abs(clip.xy) >= clip.w)) return;
    int2 pixel = min(int2((clip.xy / clip.w * 0.5 + 0.5) * frame.screen.xy), int2(frame.screen.xy) - 1);
    float z = depth[pixel];
    if (z >= 1 || length(worldPosition(pixel, z) - frame.camera.xyz) >
                    length(center - frame.camera.xyz) + frame.grid.w * 0.9)
        surface[dst] = 0;
}

// Separable squared Euclidean distance transform, truncated at four cells.
// Low 24 bits carry the closest surface coordinate. High byte holds squared distance.
groupshared uint tile[768];

uint seedAt(int3 c)
{
    if (!inside(c)) return EMPTY;
    return surface[address(c)] ? uint(c.x | (c.y << 8) | (c.z << 16)) : EMPTY;
}

uint nearestSeed(uint slot, uint stride)
{
    GroupMemoryBarrierWithGroupSync();
    uint best = EMPTY;
    [unroll]
    for (int i = -BAND; i <= BAND; ++i)
    {
        uint v = tile[slot + (i + BAND) * stride];
        if (v != EMPTY) best = min(best, v + (uint(i * i) << 24));
    }
    return best;
}

// Load one group plus a four-cell halo on each side along the active axis.
[numthreads(8,4,8)]
void DistanceX(uint3 id : SV_DispatchThreadID, uint3 local : SV_GroupThreadID)
{
    uint slot = local.x + 16 * (local.y + 4 * local.z);
    tile[slot] = seedAt(int3(id) - int3(BAND,0,0));
    tile[slot + 8] = seedAt(int3(id) + int3(BAND,0,0));
    // Even out-of-range lanes have to participate in the shared-memory barrier.
    uint best = nearestSeed(slot, 1);
    if (inside(id)) field[id] = best;
}

[numthreads(8,4,8)]
void DistanceY(uint3 id : SV_DispatchThreadID, uint3 local : SV_GroupThreadID)
{
    uint slot = local.x + 8 * (local.y + 12 * local.z);
    tile[slot] = EMPTY;
    tile[slot + 32] = EMPTY;
    if (inside(id)) tile[slot + 32] = field[id];
    tile[slot + 64] = EMPTY;
    if (inside(int3(id) - int3(0,BAND,0))) tile[slot] = field[id - uint3(0,BAND,0)];
    if (inside(int3(id) + int3(0,BAND,0))) tile[slot + 64] = field[id + uint3(0,BAND,0)];
    uint best = nearestSeed(slot, 8);
    if (inside(id)) scratch[id] = best;
}

[numthreads(8,4,8)]
void DistanceZ(uint3 id : SV_DispatchThreadID, uint3 local : SV_GroupThreadID)
{
    uint slot = local.x + 8 * (local.y + 4 * local.z);
    tile[slot] = EMPTY;
    tile[slot + 256] = EMPTY;
    if (inside(int3(id) - int3(0,0,BAND))) tile[slot] = scratch[id - uint3(0,0,BAND)];
    if (inside(int3(id) + int3(0,0,BAND))) tile[slot + 256] = scratch[id + uint3(0,0,BAND)];
    uint best = nearestSeed(slot, 32);
    if (!inside(id)) return;
    float d = BAND;
    if ((best >> 24) <= BAND * BAND)
    {
        int3 seed = int3(best & 255, (best >> 8) & 255, (best >> 16) & 255);
        // Observed surfaces are open sheets. Sign is local to the nearest normal.
        float3 n = unpackNormal(surface[address(seed)]);
        d = sqrt(float(best >> 24)) * (dot(float3(int3(id) - seed), n) < 0 ? -1 : 1);
    }
    field[id] = asuint(d);
}

float visibility(float3 p)
{
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        if (i >= frame.sunDirection.w) break;
        float4 clip = mul(frame.lightVP[i], float4(p, 1));
        float3 uv = clip.xyz / clip.w;
        uv.xy = uv.xy * 0.5 + 0.5;
        if (all(uv > 0) && all(uv < 1))
        {
            uint w, h;
            shadows[i].GetDimensions(w, h);
            uint2 pixel = min(uint2(uv.xy * uint2(w, h)), uint2(w, h) - 1);
            return shadows[i][pixel] + 0.001 >= uv.z ? 1.0 : 0.1;
        }
    }
    return 1;
}

// Re-light at the hit so previously observed surfaces can respond to a moving sun.
float3 radiance(int3 cell, uint s)
{
    float3 n = unpackNormal(s);
    float3 p = worldCenter(cell) + n * (frame.grid.w * 0.5);
    // As in LightPassDir, the scene stores the direction the sunlight travels.
    float3 toSun = -frame.sunDirection.xyz / max(length(frame.sunDirection.xyz), 1e-5);
    float3 light = frame.sunColor.rgb * saturate(dot(n, toSun)) * visibility(p);
    [loop]
    for (int i = 0; i < int(frame.sunColor.w); ++i)
    {
        float3 v = frame.lightPosition[i].xyz - p;
        float dist = max(0.001, length(v));
        float falloff = saturate(1 - dist / max(frame.lightPosition[i].w, 0.001));
        light += frame.lightColor[i].rgb * saturate(dot(n, v / dist)) * falloff * falloff;
    }
    return unpackColor(s) * light * INV_PI;
}

// Distances are center-to-center in cell units. Subtract the sample offset and
// voxel half diagonal before skipping. Near surfaces, advance to the next face.
bool march(float3 world, float3 dir, float maxLength, int budget, out int3 cell, out int steps)
{
    float3 start = world / frame.grid.w - frame.origin.xyz;
    float3 inv = rcp(float3(abs(dir.x) < 1e-7 ? 1e-7 : dir.x,
                            abs(dir.y) < 1e-7 ? 1e-7 : dir.y,
                            abs(dir.z) < 1e-7 ? 1e-7 : dir.z));
    float3 a = -start * inv, b = (frame.grid.xyz - start) * inv;
    float3 lo = min(a,b), hi = max(a,b);
    float t = max(0.0, max(max(lo.x,lo.y),lo.z)) + 0.001;
    float end = min(maxLength / frame.grid.w, min(min(hi.x,hi.y),hi.z));
    cell = 0;
    [loop]
    for (steps = 0; steps < budget && t < end; ++steps)
    {
        float3 p = start + dir * t;
        cell = int3(floor(p));
        if (!inside(cell)) return false;
        float d = abs(asfloat(field[cell]));
        if (d < 0.5) return true;
        float3 f = p - cell;
        float3 next = (step(0.0.xxx, dir) - f) * inv;
        float face = min(next.x, min(next.y, next.z));
        t += max(face + 0.001, d - length(f - 0.5) - 0.867);
    }
    return false;
}

float3 cosineRay(uint2 p, float3 n, float sampleIndex)
{
    uint hash = p.x * 1664525u + p.y * 1013904223u;
    hash = (hash ^ (hash >> 16)) * 2246822519u;
    hash ^= hash >> 13;
    float2 uv = frac(float2(hash & 65535, hash >> 16) / 65536.0 + sampleIndex * float2(0.75487767, 0.5698403));
    float3 tangent = normalize(cross(abs(n.y) > 0.95 ? float3(1,0,0) : float3(0,1,0), n));
    float sn, cs;
    sincos(uv.x * 6.2831853, sn, cs);
    return (cs * tangent + sn * cross(n, tangent)) * sqrt(uv.y) + n * sqrt(1 - uv.y);
}

[numthreads(8,8,1)]
void ClearHistory(uint3 id : SV_DispatchThreadID)
{
    if (all(id.xy < uint2(frame.screen.zw))) previous[id.xy] = 0;
}

int2 samplePixel(int2 halfPixel)
{
    return min(halfPixel * 2 + 1, int2(frame.screen.xy) - 1);
}

// The shared environment map already contains the cosine integral around the normal.
float3 diffuseIBL(float3 n, int2 pixel)
{
    float longitude = dot(n.xz, n.xz) > 1e-8 ? atan2(n.x, n.z) * INV_PI : 0;
    float2 uv = float2(longitude, -n.y) * 0.5 + 0.5;
    float3 irradiance = environmentMap.SampleLevel(environmentMapSampler, uv, 0).rgb;
    float ao = frame.ibl.y > 0 ? occlusion[pixel].x : 1;
    return pow(max(irradiance, 0), frame.ibl.xxx) * ao * frame.ibl.z;
}

[numthreads(8,8,1)]
void Trace(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= uint2(frame.screen.zw))) return;
    int2 pixel = samplePixel(id.xy);
    float z = depth[pixel];
    float3 n = normals[pixel].xyz;
    if (z >= 1 || dot(n,n) < 0.1)
    {
        indirect[id.xy] = 0;
        return;
    }
    float3 p = worldPosition(pixel, z);
    n = normalize(n);
    float3 sky = diffuseIBL(n, pixel);
    float3 result = sky;
    float3 local = p / frame.grid.w - frame.origin.xyz;
    float3 edge = min(local, frame.grid.xyz - local);
    float edgeDistance = min(edge.x, min(edge.y, edge.z)) * frame.grid.w;
    if (edgeDistance > 0)
    {
        float fade = saturate(edgeDistance / max(frame.sampling.y, 1e-5));
        int rays = int(frame.sampling.x);
        float3 sum = 0;
        [loop]
        for (int i = 0; i < rays; ++i)
        {
            float3 dir = cosineRay(id.xy, n, frame.camera.w * rays + i);
            float3 start = p + (n * frame.trace.w + dir * 0.4) * frame.grid.w;
            int3 hit;
            int steps;
            if (march(start, dir, frame.trace.x, int(frame.trace.y), hit, steps))
            {
                uint s = surface[address(hit)];
                if (dot(unpackNormal(s), dir) < 0) sum += radiance(hit, s);
            }
            else sum += sky;
        }
        result = lerp(sky, sum / rays, fade);
        float4 prev = mul(frame.previousVP, float4(p, 1));
        if (frame.debug.w == 0 && prev.w > 0 && all(abs(prev.xy) < prev.w))
        {
            int2 q = int2((prev.xy / prev.w * 0.5 + 0.5) * frame.screen.xy * 0.5);
            float4 old = previous[min(q, int2(frame.screen.zw) - 1)];
            if (old.a > 0 && abs(old.a - prev.w) < max(0.08, prev.w * 0.012))
                result = lerp(result, old.rgb, frame.trace.z);
        }
    }
    indirect[id.xy] = float4(result, mul(frame.vp, float4(p, 1)).w);
}

[numthreads(8,8,1)]
void Composite(uint3 id : SV_DispatchThreadID)
{
    int2 pixel = id.xy;
    if (any(pixel >= int2(frame.screen.xy))) return;
    bool debugOnly = frame.debug.x > 0;
    float z = depth[pixel];
    float3 n = normals[pixel].xyz;
    float3 bounce = 0;
    if (z < 1 && dot(n,n) > 0.1)
    {
        float viewZ = mul(frame.vp, float4(worldPosition(pixel, z), 1)).w;
        float weight = 0;
        [unroll]
        for (int y = -1; y <= 1; ++y)
        {
            [unroll]
            for (int x = -1; x <= 1; ++x)
            {
                int2 q = clamp(pixel / 2 + int2(x,y), 0, int2(frame.screen.zw) - 1);
                float4 gi = indirect[q];
                int2 source = samplePixel(q);
                float similarity = saturate(dot(n, normals[source].xyz));
                float2 offset = float2(pixel - source);
                float w = exp2(-0.28 * dot(offset, offset) - abs(gi.a - viewZ) / max(0.04, viewZ * 0.006));
                w *= gi.a > 0 ? pow(similarity, 8) : 0;
                bounce += gi.rgb * w;
                weight += w;
            }
        }
        // A subpixel surface may have no matching sample at half resolution.
        if (weight > 0.001) bounce /= weight;
        else bounce = diffuseIBL(normalize(n), pixel);
        bounce *= albedo[pixel].rgb * (1 - material[pixel].y) * frame.debug.z;
    }
    float4 base = scene[pixel];
    scene[pixel] = debugOnly ? float4(bounce, 1) : float4(base.rgb + bounce, base.a);
}

float3 inspectSlice(float2 uv, bool horizontal)
{
    float2 size = horizontal ? frame.grid.xz : frame.grid.xy;
    float scale = min(frame.screen.x / size.x, frame.screen.y / size.y);
    float2 p = (uv - 0.5) * frame.screen.xy / scale + size * 0.5;
    if (any(p < 0) || any(p >= size)) return float3(0.012, 0.016, 0.024);
    int3 cell = horizontal ? int3(p.x, round(frame.debug.y * (frame.grid.y - 1)), p.y)
                           : int3(p.x, frame.grid.y - 1 - floor(p.y), round(frame.debug.y * (frame.grid.z - 1)));
    float d = asfloat(field[cell]);
    if (d == 0) return 2.0.xxx;
    float3 color = d < 0 ? float3(1, 0.23, 0.04) : float3(0.04, 0.42, 1);
    float gridLine = any(frac(p / 20.0) < 0.01) ? 0.04 : 0;
    return color * (0.028 + 0.95 * saturate(1 - abs(d) / BAND)) + gridLine;
}

// Determine the face the debug ray entered, independently of the stored surface normal.
float3 inspectVoxel(int3 cell, float3 dir, uint surfaceValue)
{
    float3 origin = (frame.camera.xyz - worldCenter(cell)) / frame.grid.w;
    float3 facing = step(0.0.xxx, dir) * 2 - 1;
    float3 entry = (-origin * facing - 0.5) / max(abs(dir), 1e-7);
    float t = max(entry.x, max(entry.y, entry.z));
    float3 local = abs(origin + dir * t);
    float edge, shade;
    if (entry.x == t)
    {
        edge = max(local.y, local.z);
        shade = dir.x > 0 ? 0.52 : 0.35;
    }
    else if (entry.y == t)
    {
        edge = max(local.x, local.z);
        shade = dir.y > 0 ? 0.20 : 1.1;
    }
    else
    {
        edge = max(local.x, local.y);
        shade = 0.78;
    }
    float seam = smoothstep(0.435, 0.5, edge);
    return unpackColor(surfaceValue) * shade * (1 - 0.38 * seam);
}

[numthreads(8,8,1)]
void Visualize(uint3 id : SV_DispatchThreadID)
{
    if (any(id.xy >= uint2(frame.screen.xy))) return;
    int mode = int(frame.debug.x);
    float2 uv = (id.xy + 0.5) / frame.screen.xy;
    float3 color = float3(0.012, 0.016, 0.024);
    if (mode == 1 || mode == 2)
        color = inspectSlice(uv, mode == 1);
    else
    {
        float3 dir = normalize(worldPosition(id.xy, 0.5) - frame.camera.xyz);
        int3 hit;
        int steps;
        if (march(frame.camera.xyz, dir, 10000, 192, hit, steps))
        {
            uint s = surface[address(hit)];
            if (mode == 3) color = unpackColor(s);
            if (mode == 4) color = unpackNormal(s) * 0.5 + 0.5;
            if (mode == 5) color = radiance(hit, s);
            if (mode == 8) color = inspectVoxel(hit, dir, s);
        }
        if (mode == 6)
        {
            float v = saturate(steps / 96.0);
            color = float3(v * v, 2 * v * (1 - v), 1 - v) * step(1, steps);
        }
    }
    scene[id.xy] = float4(color, 1);
}
