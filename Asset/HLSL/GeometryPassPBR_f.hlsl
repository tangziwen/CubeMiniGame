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
Texture2D<float4> MetallicMap : register(t2);
SamplerState MetallicMapSampler : register(s2);
Texture2D<float4> RoughnessMap : register(t3);
SamplerState RoughnessMapSampler : register(s3);
Texture2D<float4> NormalMap : register(t4);
SamplerState NormalMapSampler : register(s4);

float3 CalcBumpedNormal(PSInput input, float3 inputNormal)
{
    float3 Normal = dot(inputNormal, inputNormal) > 1e-8 ? normalize(inputNormal) : float3(0, 1, 0);
    float3 Tangent = input.v_tangent - dot(input.v_tangent, Normal) * Normal;
    float tangentLength2 = dot(Tangent, Tangent);
    Tangent *= rsqrt(max(tangentLength2, 1e-8));
    float3 Bitangent = cross(Tangent, Normal);
    float3 BumpMapNormal = NormalMap.Sample(NormalMapSampler, input.v_texcoord).xyz;
    BumpMapNormal.y = 1.0 - BumpMapNormal.y;
    BumpMapNormal = 2.0 * BumpMapNormal - float3(1.0, 1.0, 1.0);
    float3 NewNormal;
    float3x3 TBN = float3x3(Tangent, Bitangent, Normal);
    NewNormal = mul(BumpMapNormal, TBN);

    return tangentLength2 > 1e-8 && dot(NewNormal, NewNormal) > 1e-8 ? normalize(NewNormal) : Normal;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 col = DiffuseMap.Sample(DiffuseMapSampler, input.v_texcoord);
    col.rgb = pow(col.rgb, (float3)(2.2)) * input.fragColor.rgb;
    col.rgb *= input.v_color;
    output.out_albedo = col;
    output.out_position = float4(0, 0, 0, 1.0);
    output.out_normal = float4(CalcBumpedNormal(input, input.v_normal), 1.0);
    output.out_mix = float4(RoughnessMap.Sample(RoughnessMapSampler, input.v_texcoord).r, MetallicMap.Sample(MetallicMapSampler, input.v_texcoord).r, 0, 1.0);
    return output;
}
