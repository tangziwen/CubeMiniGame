layout(set = 0, binding = 1) uniform sampler2D displayColor;
layout(location = 0) out vec4 out_Color;

void main()
{
    vec4 encoded = texelFetch(displayColor, ivec2(gl_FragCoord.xy), 0);
    vec3 linear = mix(pow((encoded.rgb + 0.055) / 1.055, vec3(2.4)), encoded.rgb / 12.92,
        lessThanEqual(encoded.rgb, vec3(0.04045)));
    out_Color = vec4(linear, encoded.a);
}
