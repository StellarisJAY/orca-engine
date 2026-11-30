#version 450

layout(location = 0) in VertexOut {
    vec3 world_position;
    vec2 uv;
} vertex_out;

// 帧全局uniforms
layout(std140, set=0, binding=0) uniform FrameUniforms {
    mat4 view;
    mat4 projection;
    vec4 camera_position;
    vec2 screen_size;
} frame_uniforms;

// group=2 gbuffer textures
layout(set=2, binding=0) uniform sampler gbuffer_sampler;
layout(set=2, binding=1) uniform texture2D gbuffer_position;
layout(set=2, binding=2) uniform texture2D gbuffer_normal;
layout(set=2, binding=3) uniform texture2D gbuffer_metallic_roughness;
layout(set=2, binding=4) uniform texture2D gbuffer_albedo; 

layout(location=0) out vec4 frag_color;

void main()
{
    vec2 uv = gl_FragCoord.xy / frame_uniforms.screen_size;
    vec3 world_position = texture(sampler2D(gbuffer_position, gbuffer_sampler), uv).rgb;
    vec3 normal = texture(sampler2D(gbuffer_normal, gbuffer_sampler), uv).rgb;
    vec2 metallic_roughness = texture(sampler2D(gbuffer_metallic_roughness, gbuffer_sampler), uv).rg;
    float metallic = metallic_roughness.r;
    float roughness = metallic_roughness.g;
    vec3 albedo = texture(sampler2D(gbuffer_albedo, gbuffer_sampler), uv).rgb;
    // TODO fragment shader
    frag_color = vec4(albedo,1.0);
}
