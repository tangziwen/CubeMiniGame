struct PSInput
{
    float4 position : SV_Position;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

Texture2D<float4> displayColor : register(t1);
SamplerState displayColorSampler : register(s1);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 encoded = displayColor.Load(int3((int2)(input.position.xy), 0));
    float3 linearColor = lerp(pow((encoded.rgb + 0.055) / 1.055, (float3)(2.4)), encoded.rgb / 12.92,
        encoded.rgb <= (float3)(0.04045));
    output.out_Color = float4(linearColor, encoded.a);
    return output;
}
