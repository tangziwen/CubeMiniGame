struct PSInput
{
    float4 position : SV_Position;
    float4 fragColor : TEXCOORD0;
    float2 v_texcoord : TEXCOORD1;
    float3 v_position : TEXCOORD2;
};

struct PSOutput
{
    float4 out_Color : SV_Target0;
};

Texture2D<float4> DepthMap : register(t1);
SamplerState DepthMapSampler : register(s1);

struct UniformBufferObjectMat
{
    float3 TU_sunDirection;
    float2 TU_winSize;
    float weather;
};
ConstantBuffer<UniformBufferObjectMat> t_shaderUnifom : register(b0);

Texture2D<float4> tint : register(t2);
SamplerState tintSampler : register(s2);
Texture2D<float4> tint2 : register(t3);
SamplerState tint2Sampler : register(s3);
Texture2D<float4> sun : register(t4);
SamplerState sunSampler : register(s4);
Texture2D<float4> moon : register(t5);
SamplerState moonSampler : register(s5);
Texture2D<float4> clouds1 : register(t6);
SamplerState clouds1Sampler : register(s6);
Texture2D<float4> clouds2 : register(t7);
SamplerState clouds2Sampler : register(s7);

#define E 0.000001
#define PI 3.141592
#define iSteps 16
#define jSteps 8

float4 decodeGamma(float4 col)
{
    return float4(pow(col.xyz, (float3)(2.2)), col.w);
}
float2 getScreenCoord(PSInput input)
{
    float2 tmp = input.position.xy;
    tmp /= t_shaderUnifom.TU_winSize;
    return tmp;
}

float2 rsi(float3 r0, float3 rd, float sr) {

    float a = dot(rd, rd);
    float b = 2.0 * dot(rd, r0);
    float c = dot(r0, r0) - (sr * sr);
    float d = (b*b) - 4.0*a*c;
    if (d < 0.0) return float2(1e5, -1e5);
    return float2((-b - sqrt(d))/(2.0*a), (-b + sqrt(d))/(2.0*a));
}

float3 atmosphere(float3 r, float3 r0, float3 pSun, float iSun, float rPlanet, float rAtmos, float3 kRlh, float kMie, float shRlh, float shMie, float g) {

    pSun = normalize(pSun);
    r = normalize(r);

    float2 p = rsi(r0, r, rAtmos);
    if (p.x > p.y) return float3(0, 0, 0);
    p.y = min(p.y, rsi(r0, r, rPlanet).x);
    float iStepSize = (p.y - p.x) / float(iSteps);

    float iTime = 0.0;

    float3 totalRlh = float3(0, 0, 0);
    float3 totalMie = float3(0, 0, 0);

    float iOdRlh = 0.0;
    float iOdMie = 0.0;

    float mu = dot(r, pSun);
    float mumu = mu * mu;
    float gg = g * g;
    float pRlh = 3.0 / (16.0 * PI) * (1.0 + mumu);
    float pMie = 3.0 / (8.0 * PI) * ((1.0 - gg) * (mumu + 1.0)) / (pow(1.0 + gg - 2.0 * mu * g, 1.5) * (2.0 + gg));

    for (int i = 0; i < iSteps; i++) {

        float3 iPos = r0 + r * (iTime + iStepSize * 0.5);

        float iHeight = length(iPos) - rPlanet;

        float odStepRlh = exp(-iHeight / shRlh) * iStepSize;
        float odStepMie = exp(-iHeight / shMie) * iStepSize;

        iOdRlh += odStepRlh;
        iOdMie += odStepMie;

        float jStepSize = rsi(iPos, pSun, rAtmos).y / float(jSteps);

        float jTime = 0.0;

        float jOdRlh = 0.0;
        float jOdMie = 0.0;

        for (int j = 0; j < jSteps; j++) {

            float3 jPos = iPos + pSun * (jTime + jStepSize * 0.5);

            float jHeight = length(jPos) - rPlanet;

            jOdRlh += exp(-jHeight / shRlh) * jStepSize;
            jOdMie += exp(-jHeight / shMie) * jStepSize;

            jTime += jStepSize;
        }

        float3 attn = exp(-(kMie * (iOdMie + jOdMie) + kRlh * (iOdRlh + jOdRlh)));

        totalRlh += odStepRlh * attn;
        totalMie += odStepMie * attn;

        iTime += iStepSize;

    }

    return iSun * (pRlh * kRlh * totalRlh + pMie * kMie * totalMie);
}

PSOutput PSMain(PSInput input)
{
    PSOutput output = (PSOutput)0;
    float depth = DepthMap.Sample(DepthMapSampler, getScreenCoord(input)).r;
    float dFactor = step(depth, 0.999995);
    float time = 0.0;
    float3 skyColor = atmosphere(
        input.v_position,
        float3(0, 6372e3, 0),
        normalize(-t_shaderUnifom.TU_sunDirection),
        50,
        6371e3,
        6471e3,
        float3(5.5e-6, 13.0e-6, 22.4e-6),
        21e-6,
        8e3,
        1.2e3,
        0.758
    );
    skyColor = 1.0 - exp(-1.0 * skyColor);

    float3 pos_norm = normalize(input.v_position);
    float3 sun_norm = normalize(-t_shaderUnifom.TU_sunDirection);

    float u = 0.5 + atan2(pos_norm.z, pos_norm.x)/(2*3.14159265);
    float v = -0.5 + asin(pos_norm.y)/3.14159265;

    float3 cloud_color = (float3)(min(t_shaderUnifom.weather*3.0/2.0,1.0))*(sun_norm.y > 0 ? 0.95 : 0.95+sun_norm.y*1.8);

    float transparency = lerp(decodeGamma(clouds2.Sample(clouds2Sampler, float2(u+time, v))).r,decodeGamma(clouds1.Sample(clouds1Sampler, float2(u+time, v))).r,(t_shaderUnifom.weather-0.5)*2.0);

    float radius = length(pos_norm-sun_norm);
    if(radius < 0.05){
        float time = clamp(sun_norm.y,0.01,1.0);
        radius = radius/0.05;
        if(radius < 1.0-0.001){

            float4 sun_color = decodeGamma(sun.Sample(sunSampler, float2(radius, time)));
            skyColor = lerp(skyColor,sun_color.rgb * 6.0,sun_color.a);
        }
    }

    float radius_moon = length(pos_norm+sun_norm);
    if(radius_moon < 0.03){

        float3 n1 = normalize(cross(-sun_norm,float3(0, 1, 0)));
        float3 n2 = normalize(cross(-sun_norm,n1));

        float x = dot(pos_norm,n1);
        float y = dot(pos_norm,n2);

        float scale = 23.57*0.5;

        float compensation = 1.4;

        skyColor = lerp(skyColor,decodeGamma(moon.Sample(moonSampler, float2(x, y)*scale*compensation+(float2)(0.5))).rgb,clamp(-sun_norm.y*3,0,1));
    }

    skyColor = lerp(skyColor,cloud_color,clamp((2-t_shaderUnifom.weather)*transparency,0,1));
    output.out_Color = float4(skyColor, lerp(1, 0, dFactor));
    return output;
}
