struct PSInput
{
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
};

struct PSOutput
{
    float4 out_albedo : SV_Target0;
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
    float3 Normal = normalize(inputNormal);
    float3 Tangent = normalize(input.v_tangent.xyz);
    Tangent = normalize(Tangent - dot(Tangent, Normal) * Normal);
    float3 Bitangent = cross(Tangent, Normal);
    float3 BumpMapNormal = NormalMap.Sample(NormalMapSampler, input.v_texcoord).xyz;
    BumpMapNormal.y = 1.0 - BumpMapNormal.y;
    BumpMapNormal = 2.0 * BumpMapNormal - float3(1.0, 1.0, 1.0);
    float3 NewNormal;
    float3x3 TBN = float3x3(Tangent, Bitangent, Normal);
    NewNormal = mul(BumpMapNormal, TBN);

    NewNormal = normalize(NewNormal);
    return NewNormal;
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float4 col = DiffuseMap.Sample(DiffuseMapSampler, input.v_texcoord);

    output.out_albedo = col;
    return output;
}
