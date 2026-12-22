struct Reduction
{
    uint2 sourceSize;
    uint sourceY;
    uint targetY;
};
ConstantBuffer<Reduction> reduction : register(b0);
Texture2D<float> depth : register(t1);
RWTexture2D<uint> pyramid : register(u2);

// All depths are nonnegative Vulkan device Z. Their float bit patterns sort as uint.
groupshared uint tile[64];

[numthreads(8, 8, 1)]
void BuildTiles(uint3 group : SV_GroupID, uint3 id : SV_DispatchThreadID, uint index : SV_GroupIndex)
{
    uint2 p = id.xy * 2;
    uint2 edge = reduction.sourceSize - 1;
    float a = max(depth[min(p, edge)], depth[min(p + uint2(1, 0), edge)]);
    float b = max(depth[min(p + uint2(0, 1), edge)], depth[min(p + 1, edge)]);
    tile[index] = asuint(max(a, b));
    [unroll]
    for (uint stride = 32; stride > 0; stride >>= 1)
    {
        GroupMemoryBarrierWithGroupSync();
        if (index < stride) tile[index] = max(tile[index], tile[index + stride]);
    }
    if (index == 0) pyramid[group.xy] = tile[0];
}

[numthreads(8, 8, 1)]
void Reduce(uint3 id : SV_DispatchThreadID)
{
    uint2 p = id.xy * 2;
    if (any(p >= reduction.sourceSize)) return;
    uint2 q = min(p + 1, reduction.sourceSize - 1);
    p.y += reduction.sourceY;
    q.y += reduction.sourceY;
    uint a = max(pyramid[p], pyramid[uint2(q.x, p.y)]);
    uint b = max(pyramid[uint2(p.x, q.y)], pyramid[q]);
    pyramid[id.xy + uint2(0, reduction.targetY)] = max(a, b);
}
