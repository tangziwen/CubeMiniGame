struct VSInput
{
    float3 inPosition : ATTRIBUTE0;
    float4 inColor : ATTRIBUTE1;
    float2 texcoord : ATTRIBUTE2;
    float3 inNormal : ATTRIBUTE3;
    float3 inTangent : ATTRIBUTE4;
    float3 a_matBlend : ATTRIBUTE5;
    uint3 a_mat : ATTRIBUTE6;
};

struct VSOutput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_normal : TEXCOORD2;
    float3 v_tangent : TEXCOORD3;
    float3 v_matBlend : TEXCOORD4;
    float v_mat[16] : TEXCOORD5;
    float3 v_worldPos : TEXCOORD22;
};

struct PSOutput
{
    float4 out_albedo : SV_Target0;
    float4 out_position : SV_Target1;
    float4 out_normal : SV_Target2;
    float4 out_mix : SV_Target3;
};

struct UniformBufferObjectMat
{
    float4 TU_color;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

struct UniformBufferObject
{
    float4x4 mvp;
    float4x4 wv;
    float4x4 TU_mMatrix;
    float4x4 view;
    float4x4 projection;
};
ConstantBuffer<UniformBufferObject> t_ObjectUniform : register(b0, space1);

Texture2D<float4> GrassTex : register(t1);
SamplerState GrassTexSampler : register(s1);
Texture2D<float4> NormalTex : register(t2);
SamplerState NormalTexSampler : register(s2);
Texture2D<float4> RoughnessTex : register(t3);
SamplerState RoughnessTexSampler : register(s3);

VSOutput VSMain(VSInput input)
{
    VSOutput output = (VSOutput)0;
    output.position = mul(t_ObjectUniform.mvp, float4(input.inPosition, 1.0));

    output.v_texcoord = input.texcoord;

    output.v_worldPos = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inPosition, 1.0))).xyz;
    output.fragColor = input.inColor * t_shaderUnifom.TU_color;
    output.v_normal = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inNormal, 0.0))).xyz;
    output.v_tangent = (mul(t_ObjectUniform.TU_mMatrix, float4(input.inTangent, 0.0))).xyz;

    int3 material = clamp(input.a_mat, (int3)(0), (int3)(15));
    output.v_mat[material.x] = input.a_matBlend.x;
    if (material.y != material.x)
    {
        output.v_mat[material.y] = input.a_matBlend.y;
    }
    if (material.z != material.x && material.z != material.y)
    {
        output.v_mat[material.z] = input.a_matBlend.z;
    }
    return output;
}

#define MAX_MATERIAL 16

float4 permute(float4 x){return (((x*34.0)+1.0)*x - 289.0 * floor((((x*34.0)+1.0)*x) / 289.0));}
float2 fade(float2 t) {return t*t*t*(t*(t*6.0-15.0)+10.0);}

float cnoise(float2 P){
  float4 Pi = floor(P.xyxy) + float4(0.0, 0.0, 1.0, 1.0);
  float4 Pf = frac(P.xyxy) - float4(0.0, 0.0, 1.0, 1.0);
  Pi = (Pi - 289.0 * floor((Pi) / 289.0));
  float4 ix = Pi.xzxz;
  float4 iy = Pi.yyww;
  float4 fx = Pf.xzxz;
  float4 fy = Pf.yyww;
  float4 i = permute(permute(ix) + iy);
  float4 gx = 2.0 * frac(i * 0.0243902439) - 1.0;
  float4 gy = abs(gx) - 0.5;
  float4 tx = floor(gx + 0.5);
  gx = gx - tx;
  float2 g00 = float2(gx.x, gy.x);
  float2 g10 = float2(gx.y, gy.y);
  float2 g01 = float2(gx.z, gy.z);
  float2 g11 = float2(gx.w, gy.w);
  float4 norm = 1.79284291400159 - 0.85373472095314 *
    float4(dot(g00, g00), dot(g01, g01), dot(g10, g10), dot(g11, g11));
  g00 *= norm.x;
  g01 *= norm.y;
  g10 *= norm.z;
  g11 *= norm.w;
  float n00 = dot(g00, float2(fx.x, fy.x));
  float n10 = dot(g10, float2(fx.y, fy.y));
  float n01 = dot(g01, float2(fx.z, fy.z));
  float n11 = dot(g11, float2(fx.w, fy.w));
  float2 fade_xy = fade(Pf.xy);
  float2 n_x = lerp(float2(n00, n01), float2(n10, n11), fade_xy.x);
  float n_xy = lerp(n_x.x, n_x.y, fade_xy.y);
  return 2.3 * n_xy;
}

float3 permute3(float3 x) { return (((x*34.0)+1.0)*x - 289.0 * floor((((x*34.0)+1.0)*x) / 289.0)); }

float snoise(float2 v)
{
  const float4 C = float4(0.211324865405187, 0.366025403784439, -0.577350269189626, 0.024390243902439);
  float2 i  = floor(v + dot(v, C.yy) );
  float2 x0 = v -   i + dot(i, C.xx);
  float2 i1;
  i1 = (x0.x > x0.y) ? float2(1.0, 0.0) : float2(0.0, 1.0);
  float4 x12 = x0.xyxy + C.xxzz;
  x12.xy -= i1;
  i = (i - 289.0 * floor((i) / 289.0));
  float3 p = permute3( permute3( i.y + float3(0.0, i1.y, 1.0))
  + i.x + float3(0.0, i1.x, 1.0));
  float3 m = max(0.5 - float3(dot(x0,x0), dot(x12.xy,x12.xy), dot(x12.zw,x12.zw)), 0.0);
  m = m*m ;
  m = m*m ;
  float3 x = 2.0 * frac(p * C.www) - 1.0;
  float3 h = abs(x) - 0.5;
  float3 ox = floor(x + 0.5);
  float3 a0 = x - ox;
  m *= 1.79284291400159 - 0.85373472095314 * ( a0*a0 + h*h );
  float3 g;
  g.x  = a0.x  * x0.x  + h.x  * x0.y;
  g.yz = a0.yz * x12.xz + h.yz * x12.yw;
  return 130.0 * dot(m, g);
}

float3 powVec(float3 data, float factor)
{
    return float3(pow(data.x, factor), pow(data.y, factor), pow(data.z, factor));
}

float4 multiUVMixed(Texture2D<float4> samp, SamplerState sampSampler, float2 UV)
{
    float4 col = samp.Sample(sampSampler, UV) * 0.4;
    col += samp.Sample(sampSampler, UV * -0.5) * 0.3;
    col += samp.Sample(sampSampler, UV * -0.25) * 0.3;
    return col;
}
float2 getUV(float2 uv, int index, out float2 theDx, out float2 theDy)
{

  float paddingPixel = 16.0;
  float totalSize = 2048.0;
  float subSize = 512.0;
  float scale = (1.0 / 4.0);
  float2 theUV = frac(uv) * scale * ((subSize - 2 * paddingPixel) / subSize);

  float2 offset = float2(index % 4, index / 4) * scale + float2(paddingPixel / totalSize, paddingPixel / totalSize);
  theDx = ddx(uv ) * scale;
  theDy = ddy(uv ) * scale;
  return theUV + offset;
}

float3 terrainNormal(VSOutput input)
{
    return dot(input.v_normal, input.v_normal) > 1e-8 ? normalize(input.v_normal) : float3(0.0, 1.0, 0.0);
}

float4 triplanarSample(VSOutput input, Texture2D<float4> samp, SamplerState sampSampler, float texIndex, float scaleFactor)
{
    int index = int(texIndex);
    float plateauSize = 0.25;
    float transitionSpeed = 1.0;
    float3 blending = abs(terrainNormal(input));
    blending = clamp(blending - plateauSize, 0.0, 1.0);
    blending = powVec(blending, transitionSpeed);
    blending /= dot(blending, float3(1.0, 1.0, 1.0));
  float2 dx_x,dy_x,dx_y,dy_y,dx_z,dy_z;
  float2 xPlane = getUV(input.v_worldPos.yz * scaleFactor, index,dx_x,dy_x);

    float4 xaxis = samp.SampleGrad(sampSampler, xPlane, dx_x, dy_x);
  float2 yPlane = getUV(input.v_worldPos.xz * scaleFactor,index, dx_y, dy_y);
    float4 yaxis = samp.SampleGrad(sampSampler, yPlane, dx_y, dy_y);
  float2 zPlane = getUV(input.v_worldPos.xy * scaleFactor,index, dx_z, dy_z);
    float4 zaxis = samp.SampleGrad(sampSampler, zPlane, dx_z, dy_z);
    return xaxis * blending.x + yaxis * blending.y + zaxis * blending.z;
}

float sum( float3 v ) { return v.x+v.y+v.z; }

float4 hash4( float2 p ) { return frac(sin(float4(1.0+dot(p,float2(37.0, 17.0)), 2.0+dot(p,float2(11.0, 47.0)), 3.0+dot(p,float2(41.0, 29.0)), 4.0+dot(p,float2(23.0, 31.0))))*103.0); }
float4 textureNoTile( Texture2D<float4> samp, SamplerState sampSampler, in float2 uv )
{
    int2 iuv = (int2)(floor( uv ));
     float2 fuv = frac( uv );

    float4 ofa = hash4( iuv + int2(0, 0) );
    float4 ofb = hash4( iuv + int2(1, 0) );
    float4 ofc = hash4( iuv + int2(0, 1) );
    float4 ofd = hash4( iuv + int2(1, 1) );

    float2 ddxUV = ddx( uv );
    float2 ddyUV = ddy( uv );

    ofa.zw = sign( ofa.zw-0.5 );
    ofb.zw = sign( ofb.zw-0.5 );
    ofc.zw = sign( ofc.zw-0.5 );
    ofd.zw = sign( ofd.zw-0.5 );

    float2 uva = uv*ofa.zw + ofa.xy, ddxa = ddxUV*ofa.zw, ddya = ddyUV*ofa.zw;
    float2 uvb = uv*ofb.zw + ofb.xy, ddxb = ddxUV*ofb.zw, ddyb = ddyUV*ofb.zw;
    float2 uvc = uv*ofc.zw + ofc.xy, ddxc = ddxUV*ofc.zw, ddyc = ddyUV*ofc.zw;
    float2 uvd = uv*ofd.zw + ofd.xy, ddxd = ddxUV*ofd.zw, ddyd = ddyUV*ofd.zw;

    float2 b = smoothstep( 0.25,0.75, fuv );

    return lerp( lerp( samp.SampleGrad(sampSampler, uva, ddxa, ddya ),
                     samp.SampleGrad(sampSampler, uvb, ddxb, ddyb ), b.x ),
                lerp( samp.SampleGrad(sampSampler, uvc, ddxc, ddyc ),
                     samp.SampleGrad(sampSampler, uvd, ddxd, ddyd ), b.x), b.y );
}

float4 textureNoTile2( Texture2D<float4> samp, SamplerState sampSampler, in float2 uv )
{
    float2 p = floor( uv );
    float2 f = frac( uv );

    float2 ddxUV = ddx( uv );
    float2 ddyUV = ddy( uv );

    float4 va = (float4)(0.0);
    float wt = 0.0;
    for( int j=-1; j<=1; j++ )
    for( int i=-1; i<=1; i++ )
    {
        float2 g = float2(float(i), float(j));
        float4 o = hash4( p + g );
        float2 r = g - f + o.xy;
        float d = dot(r,r);
        float w = exp(-5.0*d );
        float4 c = samp.SampleGrad(sampSampler, uv + o.zw, ddxUV, ddyUV );
        va += w*c;
        wt += w;
    }

    return va/wt;
}

float4 textureNoTile3( Texture2D<float4> samp, SamplerState sampSampler, in float2 x )
{

    float k = samp.Sample(sampSampler, 0.005*x ).x;

    float index = k*8.0;
    float i = floor( index );
    float f = frac( index );

    float2 offa = sin(float2(3.0, 7.0)*(i+0.0));
    float2 offb = sin(float2(3.0, 7.0)*(i+1.0));

    float2 dx = ddx(x), dy = ddy(x);

    float3 cola = samp.Sample(sampSampler, x + offa).rgb;
    float3 colb = samp.Sample(sampSampler, x + offb).rgb;

    return float4(lerp( cola, colb, smoothstep(0.2,0.8,f-0.1*sum(cola-colb))), 1.0);
}

float getDistFactor(float start, float end, float dist)
{
    if (dist > end )
    {
        return 1.0;
    }
    if(dist < start)
    {
        return 0.0;
    }
    return (dist - start)/ (end - start);
}

float3 noiseDisturb(VSOutput input, float3 color, float scaleFactor, float minVal, float maxVal)
{
    float noise = snoise(input.v_worldPos.xz * scaleFactor);
    noise = noise * 0.5 + 0.5;
    return color * lerp(float3(minVal, minVal, minVal), float3(maxVal, maxVal, maxVal), noise);
}

void findMaterialBlend(VSOutput input, out float3 weight, out float3 index)
{
    weight = (float3)(0.0);
    index = (float3)(0.0);
    for (int i = 0; i < MAX_MATERIAL; ++i)
    {
        float w = input.v_mat[i];
        if (w > weight.x)
        {
            weight = float3(w, weight.xy);
            index = float3(float(i), index.xy);
        }
        else if (w > weight.y)
        {
            weight.yz = float2(w, weight.y);
            index.yz = float2(float(i), index.y);
        }
        else if (w > weight.z)
        {
            weight.z = w;
            index.z = float(i);
        }
    }
    float total = dot(weight, (float3)(1.0));
    weight = total > 0.0 ? weight / total : float3(1.0, 0.0, 0.0);
}

float4 getTerrainTex(VSOutput input, Texture2D<float4> samp, SamplerState sampSampler)
{

  float3 weight = float3(1, 0, 0);
  float3 texIndex = float3(13, 13, 13);
  findMaterialBlend(input, weight, texIndex);
  float uv_grass = 5.0;
  float3 detailTex = triplanarSample(input, samp, sampSampler,texIndex.x ,1.0 / uv_grass).xyz * weight.x + triplanarSample(input, samp, sampSampler, texIndex.y, 1.0 / uv_grass).xyz * weight.y + triplanarSample(input, samp, sampSampler, texIndex.z, 1.0 / uv_grass).xyz * weight.z;
  return float4(detailTex, 1.0);
}
float3 CalcBumpedNormal(VSOutput input, float3 normalMapColor)
{
    float3 Normal = terrainNormal(input);
    float3 Tangent = abs(Normal.x) < 0.999 ? float3(1, 0, 0) : float3(0, 0, 1);
    Tangent = normalize(Tangent - dot(Tangent, Normal) * Normal);
    float3 Bitangent = cross(Tangent, Normal);

    float3 BumpMapNormal = normalMapColor;
    BumpMapNormal.y = 1.0 - BumpMapNormal.y;
    BumpMapNormal = 2.0 * BumpMapNormal - float3(1.0, 1.0, 1.0);
    BumpMapNormal.xy *= 0.5;
    float3 NewNormal;
    float3x3 TBN = float3x3(Tangent, Bitangent, Normal);
    NewNormal = mul(BumpMapNormal, TBN);
    return dot(NewNormal, NewNormal) > 1e-8 ? normalize(NewNormal) : Normal;
}

PSOutput PSMain(VSOutput input)
{
    PSOutput output = (PSOutput)0;
    output.out_albedo = float4(pow(getTerrainTex(input, GrassTex, GrassTexSampler).rgb, (float3)(2.2)) * input.fragColor.rgb, 1.0);

    output.out_position = float4(0.0, 0.0, 0.0, 1.0);
    output.out_normal = float4(CalcBumpedNormal(input, getTerrainTex(input, NormalTex, NormalTexSampler).rgb), 1.0);
    output.out_mix = float4(getTerrainTex(input, RoughnessTex, RoughnessTexSampler).r, 0.0, 0.0, 1.0);
    return output;
}
