#version 450

#define PI 3.1415926538

// 帧全局uniforms
layout(std140, set=0, binding=0) uniform FrameUniforms {
    mat4 view;
    mat4 projection;
    vec4 camera_position;
    vec4 ambient_color_strength;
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
    // 基础数据
    vec2 uv = gl_FragCoord.xy / frame_uniforms.screen_size;
    vec3 world_position = texture(sampler2D(gbuffer_position, gbuffer_sampler), uv).rgb;
    vec3 normal = texture(sampler2D(gbuffer_normal, gbuffer_sampler), uv).rgb;
    vec2 metallic_roughness = texture(sampler2D(gbuffer_metallic_roughness, gbuffer_sampler), uv).rg;
    float metallic = metallic_roughness.r;
    float roughness = metallic_roughness.g;
    vec3 albedo = texture(sampler2D(gbuffer_albedo, gbuffer_sampler), uv).rgb;
    vec3 ambient_color = frame_uniforms.ambient_color_strength.rgb;
    float ambient_strength = frame_uniforms.ambient_color_strength.a;

    // 光照基础数据
    vec3 V = normalize(frame_uniforms.camera_position.xyz - world_position);
    float NdotV = max(dot(V, normal), 0.001); // 法线与视角方向
    vec3 ambient = albedo * ambient_color * ambient_strength; // 环境光,无光区域颜色
    
    // TODO fragment shader
    frag_color = vec4(albedo, 1.0);
}
