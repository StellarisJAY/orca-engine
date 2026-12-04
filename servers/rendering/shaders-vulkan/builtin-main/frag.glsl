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

#define MAX_LIGHTS 128
#define LIGHT_STATUS_INDEX 0
#define LIGHT_TYPE_INDEX 1
#define LIGHT_CAST_SHADOW_INDEX 2
#define LIGHT_DEPTH_MAP_ID_INDEX 3

#define LIGHT_TYPE_DIRECTIONAL 0
#define LIGHT_TYPE_SPOT 1
#define LIGHT_TYPE_POINT 2

// group=3 binding=0 lights
layout(set=3, binding=0) uniform LightUniforms {
    vec4 lights_position[MAX_LIGHTS];
    vec4 lights_color_intensity[MAX_LIGHTS];
    vec4 lights_direction[MAX_LIGHTS];
    uint lights_flags[MAX_LIGHTS * 4];
} light_uniforms;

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
    
    // 多光源处理
    for(uint i = 0; i < MAX_LIGHTS; i++) {
        uint offset = 4 * i;
        uint light_status = light_uniforms.lights_flags[offset + LIGHT_STATUS_INDEX];
        if(light_status == 0)
            continue;
        uint light_type = light_uniforms.lights_flags[offset + LIGHT_TYPE_INDEX];
        uint cast_shadow = light_uniforms.lights_flags[offset + LIGHT_CAST_SHADOW_INDEX];
        uint depthmap_id = light_uniforms.lights_flags[offset + LIGHT_DEPTH_MAP_ID_INDEX];
        vec3 light_position = light_uniforms.lights_position[offset].xyz;
        vec3 light_direction = light_uniforms.lights_direction[offset].xyz;
        vec4 light_color = vec4(light_uniforms.lights_color_intensity[offset].rgb, 1.0);
        float light_intensity = light_uniforms.lights_color_intensity[offset].a;

        // 光照方向，点光源是全向光
        vec3 L = -light_direction;
        if(light_type == LIGHT_TYPE_POINT)
            L = light_position - world_position;
        L = normalize(L);

        // 半程向量
        vec3 half_sum = L + V;
        vec3 H = dot(half_sum, half_sum) > 1e-8 ? normalize(half_sum) : normal;
        // 需要的点乘
        float NdotH = max(dot(H, normal), 0.0); // 法线与半程
        float NdotL = max(dot(L, normal), 0.0); // 法线与光向
        float VdotH = max(dot(H, V), 0.0);      // 视线与半程
        
        // 无光面
        if(NdotL == 0.0)
        {
            continue;
        }

        // 有光面，走PBR渲染
    }

    // TODO fragment shader
    frag_color = vec4(normal, 1.0);
}
