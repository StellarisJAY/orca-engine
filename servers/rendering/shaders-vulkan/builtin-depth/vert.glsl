#version 450

// 物体顶点坐标
layout(location = 0) in vec3 a_position;

layout(std140, set=0, binding=1) uniform ObjectUniform {
    mat4 model; // 物体世界空间变换
} object_uniform;

layout(std140, set=1, binding=0) uniform ShadowUniform {
    mat4 light_space_view;
    mat4 light_space_proj;
} shadow_uniform;

void main()
{
    // 从灯光位置观察世界
    gl_Position = shadow_uniform.light_space_proj * shadow_uniform.light_space_view * object_uniform.model * vec4(a_position, 1.0);
    gl_Position.y = -gl_Position.y;
}