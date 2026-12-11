#version 450

#define PI 3.1415926538

layout(location=0) out float g_ssao_factor;

// 帧全局uniforms
layout(std140, set=0, binding=0) uniform FrameUniforms {
    mat4 view;
    mat4 projection;
    vec4 camera_position;
    vec4 ambient_color_strength;
    vec2 screen_size;
} frame_uniforms;

#define SSAO_KERNEL_SIZE 64
#define RADIUS 1.0

// group=2 gbuffer textures
layout(set=1, binding=0) uniform sampler2D gbuffer_normal;
layout(set=1, binding=1) uniform sampler2D gbuffer_depth;
layout(std140, set=1, binding=2) uniform SSAOUniforms {
    // 随机生成的SSAO采样点，半球局部坐标, CPU侧初始化时生成
    vec4 kernels[SSAO_KERNEL_SIZE];
} ssao_uniforms;
layout(set=1, binding=3) uniform sampler2D noise; // 随机TBN生成的噪声图
layout(set=1, binding=4) uniform sampler2D gbuffer_position;

void main()
{
    vec2 coords = gl_FragCoord.xy / frame_uniforms.screen_size;
    vec3 normal = normalize(texture(gbuffer_normal, coords)).xyz;
    vec3 frag_pos = texture(gbuffer_position, coords).xyz;
    
    // 生成TBN
    vec2 noise_uv = gl_FragCoord.xy / 4; // 4 = 噪声尺寸
    vec3 random_vec = texture(noise, noise_uv).xyz;
    vec3 tangent = normalize(random_vec - normal * dot(random_vec, normal));
    vec3 bitangent = cross(normal, tangent);
    mat3 TBN = mat3(tangent, bitangent, normal);
    
    // 采样点深度采样
    float occlusion = 0.0;
    for(uint i = 0; i < SSAO_KERNEL_SIZE; i++)
    {
        // 采样点的世界坐标，先从切向空间转世界空间，再从frag_pos加半球体的随机采样向量得到采样点
        vec3 sample_vec = TBN * ssao_uniforms.kernels[i].xyz;
        vec4 pos = vec4(frag_pos + sample_vec * RADIUS, 1.0);
        // 转到NDC
        pos = frame_uniforms.projection * frame_uniforms.view * pos;
        vec3 sample_pos = pos.xyz / pos.w;
        vec2 sample_uv = sample_pos.xy * 0.5 + 0.5;
        // 采样点深度
        float sample_depth = texture(gbuffer_depth, sample_uv).r;
        // float rangeCheck = smoothstep(0.0, 1.0, RADIUS / abs(frag_pos.z - sample_depth));
        occlusion += (sample_depth < sample_pos.z ? 1.0 : 0.0);    
    }
    // 采样均值
    g_ssao_factor = 1.0 - occlusion / SSAO_KERNEL_SIZE;
}