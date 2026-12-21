struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
    float4 v_color : TEXCOORD4;
};

struct PSOutput
{
    float4 out_color : SV_Target0;
};

Texture2D<float4> DiffuseMap : register(t1);
SamplerState DiffuseMapSampler : register(s1);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 col = DiffuseMap.Sample(DiffuseMapSampler, input.v_texcoord);
    col.rgb = pow(col.rgb, (float3)(2.2)) * input.fragColor.rgb * input.v_color.rgb;
    col.a *= input.v_color.a;
    output.out_color = col;
    return output;
}
