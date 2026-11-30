#version 450

// 顶点数据
layout(location = 0) in vec3 a_position;

// 帧全局uniforms
layout(std140, set=0, binding=0) uniform FrameUniforms {
    mat4 view;
    mat4 projection;
    vec4 camera_position;
} frame_uniforms;

// 物体uniforms
layout(std140, set=0, binding=1) uniform ObjectUniforms {
    mat4 model;
} object_uniforms;

void main()
{
    gl_Position = frame_uniforms.projection 
                * frame_uniforms.view 
                * object_uniforms.model 
                * vec4(a_position, 1);
    gl_Position.y = -gl_Position.y;
}
