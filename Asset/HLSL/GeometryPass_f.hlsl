struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
    float3 v_color : TEXCOORD4;
};

struct PSOutput
{
    float4 out_albedo : SV_Target0;
    float4 out_position : SV_Target1;
    float4 out_normal : SV_Target2;
    float4 out_mix : SV_Target3;
};

Texture2D<float4> DiffuseMap : register(t1);
SamplerState DiffuseMapSampler : register(s1);

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
  float4 col = DiffuseMap.Sample(DiffuseMapSampler, input.v_texcoord);
  col.rgb = pow(col.rgb, (float3)(2.2)) * input.fragColor.rgb * input.v_color.rgb;
  output.out_albedo = col;
    output.out_position = float4(0, 0, 0, 1.0);
    output.out_normal = float4(normalize(input.v_normal), 1.0);
    output.out_mix = float4(1, 0, 0, 1.0);
    return output;
}
