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

#define DEPTHMAP_ATLAS_SIZE 4096
#define DEPTHMAP_W 512
#define DEPTHMAP_H 512

// group=3 binding=0 lights
layout(set=3, binding=0) uniform LightUniforms {
    vec4 lights_position[MAX_LIGHTS];
    vec4 lights_color_intensity[MAX_LIGHTS];
    vec4 lights_direction[MAX_LIGHTS];
    uvec4 lights_flags[MAX_LIGHTS];
    vec4 lights_args[MAX_LIGHTS];
    mat4 lights_view[MAX_LIGHTS]; // 灯光空间变换
    mat4 lights_projection[MAX_LIGHTS];// 灯光投影变换
} light_uniforms;
// group=3 binding=1 lights 深度图图集
layout(set=3, binding=1) uniform sampler2D light_depthmap_atlas;

layout(location=0) out vec4 frag_color;

// 法线分布函数，微表面模型，表面越光滑，法线越接近半程向量，高光越集中
float GGX(float NdotH, float roughness)
{
    float a2 = roughness * roughness * roughness * roughness;
    return a2 / (PI * pow(NdotH * NdotH * (a2 - 1) + 1, 2));
}

// 菲涅尔方程，不同视线方向反射光不同
vec3 Fresnel(float VdotH, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
}

float GeometrySchlickGGX(float NdotV, float k)
{
    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / denom;
}

// 几何分布，表面自遮挡，越粗糙遮挡越严重
float GeometrySmith(float NdotV, float NdotL, float k)
{
    float ggx1 = GeometrySchlickGGX(NdotV, k);
    float ggx2 = GeometrySchlickGGX(NdotL, k);

    return ggx1 * ggx2;
}

// 带范围截断的灯光距离衰减系数
float DistanceAttenuation(float d, float kc, float kl, float kq, float radius)
{
    float base = 1.0 / (kc + kl * d + kq * d * d);
    float t = clamp(d / radius, 0.0, 1.0);
    float window = 1.0 - t * t;
    return base * window * window;
}

// 阴影采样
float ShadowMap(vec3 world_position, mat4 light_view, mat4 light_proj, uint idx, float NdotL)
{
    vec4 light_space_pos = light_proj * light_view * vec4(world_position, 1.0);
    vec3 pos = light_space_pos.xyz / light_space_pos.w;
    pos = pos * 0.5 + 0.5;
    float depth = pos.z;
    uint cols = DEPTHMAP_ATLAS_SIZE / DEPTHMAP_W;
    vec2 off = vec2(idx / cols, idx % cols) * vec2(DEPTHMAP_W, DEPTHMAP_H);
    float texture_depth = texture(light_depthmap_atlas, pos.xy + off).r;

    float bias = max(0.05 * (1.0 - NdotL), 0.005);
    float shadow = 0.0;
    vec2 texelSize = 1.0 / vec2(DEPTHMAP_ATLAS_SIZE, DEPTHMAP_ATLAS_SIZE);
    for(int x = -1; x <= 1; ++x)
    {
        for(int y = -1; y <= 1; ++y)
        {
            float pcfDepth = texture(light_depthmap_atlas, off + pos.xy + vec2(x, y) * texelSize).r; 
            shadow += depth - bias > pcfDepth ? 1.0 : 0.0;        
        }    
    }
    shadow /= 9.0;

    return shadow;
}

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
    
    vec3 out_color = ambient;
    vec3 f_diffuse = albedo / PI;
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);

    // 多光源处理
    for(uint i = 0; i < MAX_LIGHTS; i++) {
        uint offset = 4 * i;
        uint light_status = light_uniforms.lights_flags[i].x;
        if(light_status == 0)
            continue;
        uint light_type = light_uniforms.lights_flags[i].y;
        uint cast_shadow = light_uniforms.lights_flags[i].z;
        uint depthmap_id = light_uniforms.lights_flags[i].w;
        vec3 light_position = light_uniforms.lights_position[i].xyz;
        vec3 light_direction = light_uniforms.lights_direction[i].xyz;
        float light_radius = light_uniforms.lights_direction[i].w;
        vec3 light_color = light_uniforms.lights_color_intensity[i].rgb;
        float light_intensity = light_uniforms.lights_color_intensity[i].a;
        // 衰减参数
        float kc = light_uniforms.lights_args[i].x;
        float kl = light_uniforms.lights_args[i].y;
        float kd = light_uniforms.lights_args[i].z;
        // 光照空间变换
        mat4 light_space_view = light_uniforms.lights_view[i];
        mat4 light_space_proj = light_uniforms.lights_projection[i];

        // 非平行光，光照距离
        vec3 to_light = light_position - world_position;
        float distance_to_light = length(to_light);
        float distance_attenuation = 1.0;
        if(light_type != LIGHT_TYPE_DIRECTIONAL)
        {
            distance_attenuation = DistanceAttenuation(distance_to_light, kc, kl, kd, light_radius);
        }

        // 光照方向，点光源是全向光
        vec3 L = -light_direction;
        if(light_type == LIGHT_TYPE_POINT)
        {
            L = to_light;
        }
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

        // 有光面，PBR渲染
        float D = GGX(NdotH, roughness);
        vec3 F = Fresnel(VdotH, F0);
        float G = GeometrySmith(NdotV, NdotL, pow(roughness + 1.0, 2.0) / 8.0);
        vec3 f_specular = D * F * G / (4.0 * NdotV * NdotL);

        vec3 Kd = (1.0 - F) * (1.0 - metallic);
        // 灯光强度
        vec3 radiance = light_color * max(light_intensity, 0.0);
        // 渲染方程反射部分 
        vec3 Lo = (Kd * f_diffuse + f_specular) * radiance * NdotL * distance_attenuation;
        float shadow = ShadowMap(world_position, light_space_view, light_space_proj, depthmap_id, NdotL);
        out_color += Lo * (1.0 - shadow);
    }

    frag_color = vec4(out_color, 1.0);
}
