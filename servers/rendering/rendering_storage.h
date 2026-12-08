#pragma once

#include "object/rid.h"
#include "math/transform_3d.h"
#include "math/projection.h"
#include "math/vector2.h"
#include "math/vector3.h"
#include "math/color.h"
#include "rendering_device_refactor.h"
#include <cstdint>
#include <vector>
#include "texture_atlas.h"

struct SceneData
{
    RID main_camera = 0;
    RID env = 0;
    std::vector<RID> lights;
};

struct SkyboxData
{
    /// @brief 天空盒立方体顶点缓存
    GPUBufferHandle cube_vertices;
    /// @brief 天空盒立方体索引缓冲
    GPUBufferHandle cube_indicies;
    /// @brief 天空盒立方体贴图
    TextureHandle cubemap_texture;
    /// @brief 采样器
    SamplerDesc cubemap_sampler;
};

struct EnvironmentData
{
    Color ambient_color = {255, 255, 255, 255};
    float ambient_strength = 1.0;

    RID skybox = 0;
};

struct Surface
{
    // GPU 侧资源（device 创建并持有）。
    uint32_t surface = 0; // device surface 句柄（OpenGL: VAO）
    uint32_t index_count = 0;
    RID material = 0;
    GPUBufferHandle vertex_buffer;
    GPUBufferHandle index_buffer;
};

struct MeshData
{
    std::vector<Surface> surfaces;
};

struct MaterialData
{
    Color albedo;
    float metallic = 0;
    float roughness = 0.5;
    float specular = 1.0;
    Vector2 uv_scale = {1.0, 1.0};
    float normal_scale = 1.0;
    float ao_strength = 1.0;
    float emission = 0.0;
    float parallax_scale = 0.02;
    bool parallax_flip = false;

    // 位掩码记录哪些槽位真正有可用贴图，位序与 TextureSlot 一致。
    uint32_t texture_mask = 0;

    RID texture_albedo = 0;
    RID texture_normal = 0;
    RID texture_roughness = 0;
    RID texture_metallic = 0;
    RID texture_ao = 0;
    RID texture_height = 0;

    BindGroupHandle bind_group;

    GPUBufferHandle uniform_buffer;
    SamplerHandle sampler;
    std::vector<TextureViewHandle> texture_views;
};

struct TextureData
{
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t channels = 4;
    uint8_t layers = 1; // 区分2D和3D贴图的层数
    bool srgb = true;
    bool repeat = true;
    bool linear_filter = true;
    bool mipmap = false; // 创建时是否分配了完整 mip 链
    TextureHandle handle;
    Format format;
    /// @brief texture上绑定的sampler
    SamplerHandle sampler;
};

struct CameraData
{
    Transform3D transform;
    Projection projection;
};

struct InstanceData
{
    Transform3D transfrom;
    RID mesh = 0;
    RID scene = 0;
    bool visible = false;
    RID override_material = 0;
};

// 灯光类型，保持和main_pass shader同步

/// @brief 平行光
static constexpr uint32_t LIGHT_TYPE_DIRECTIONAL = 0;
/// @brief 聚光灯
static constexpr uint32_t LIGHT_TYPE_SPOT = 1;
/// @brief 点光源
static constexpr uint32_t LIGHT_TYPE_POINT = 2;

struct LightData
{
    Transform3D transform;
    Vector3 direction = Vector3::ZERO;
    Transform3D light_space_transform;
    Projection light_space_projection;

    /// @brief uniform buffer中的下标
    uint32_t uniform_idx = 0;
    Color final_color;
    uint32_t type;
    Color base_color;
    float temperature = 6500.0f;
    float intensity = 1.0f;
    bool cast_shadow = false;
    bool visible = true;
    float distance = 5.0f;

    uint32_t shadow_size = 1024;
    real_t shadow_range = 20.0f;
    real_t shadow_distance = 100.0f;

    real_t kc = 1.0;
    real_t kl = 0.7;
    real_t kq = 1.8;

    // 阴影深度图
    TextureAtlasEntry depthmap_entry;
};

struct ShaderData
{
    uint64_t shader_program; // OpenGL create program
};

/// @brief 绘制的instance数据
struct DrawItem
{
    Transform3D transform;
    uint32_t surface = 0;
    uint32_t index_count = 0;
    GPUBufferHandle vertex_buffer;
    GPUBufferHandle index_buffer;
    MaterialData *material = 0;
};

class RenderingStorage
{
public:
    RIDStorage<CameraData> cameras{RIDType::Camera};
    RIDStorage<MeshData> meshes{RIDType::Mesh};
    RIDStorage<InstanceData> instances{RIDType::Instance};
    RIDStorage<ShaderData> shaders{RIDType::Shader};
    RIDStorage<SceneData> scenes{RIDType::Scene};
    RIDStorage<EnvironmentData> environments{RIDType::Environment};
    RIDStorage<MaterialData> materials{RIDType::Material};
    RIDStorage<LightData> lights{RIDType::Light};
    RIDStorage<TextureData> textures{RIDType::Texture};
    RIDStorage<SkyboxData> skyboxes{RIDType::Skybox};
};
