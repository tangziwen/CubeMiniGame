#extension GL_ARB_separate_shader_objects : enable


layout(set = 0, binding = 0) uniform UniformBufferObjectMat {
    vec4 TU_color;
} t_shaderUnifom;

layout(set = 1, binding = 0) uniform UniformBufferObject {
	mat4 mvp;
	mat4 wv;
	mat4 TU_mMatrix;
	mat4 view;
	mat4 projection;
} t_ObjectUniform;



layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec4 inColor;
layout(location = 2) in vec2 texcoord;
layout(location = 3) in vec3 inNormal;
layout(location = 4) in vec3 inTangent;

#ifdef FLAG_EnableInstanced
layout(location = 8) in mat4 a_instance_offset;
#endif

layout(location = 0) out vec4 fragColor;
layout(location = 1) out vec2 v_texcoord;
layout(location = 2) out vec3 v_normal;
layout(location = 3) out vec3 v_tangent;
void main() {
	
	
#ifdef FLAG_EnableInstanced
    vec3 cameraRight = vec3(t_ObjectUniform.view[0][0], 0.0, t_ObjectUniform.view[2][0]);
    cameraRight = normalize(cameraRight);
    vec3 up = vec3(0.0, 1.0, 0.0);
    vec3 center = a_instance_offset[3].xyz;
    vec3 world = center + cameraRight * inPosition.x * length(a_instance_offset[0].xyz)
        + up * inPosition.y * length(a_instance_offset[1].xyz);
    gl_Position = t_ObjectUniform.projection * t_ObjectUniform.view * vec4(world, 1.0);
    v_tangent = cameraRight;
    v_normal = cross(cameraRight, up);
#else
    gl_Position = t_ObjectUniform.mvp * vec4(inPosition, 1.0);
	v_normal = (t_ObjectUniform.TU_mMatrix * vec4(inNormal,0.0)).xyz;
	v_tangent = (t_ObjectUniform.TU_mMatrix * vec4(inTangent,0.0)).xyz;
#endif
	v_texcoord = texcoord;
	fragColor = inColor;
}