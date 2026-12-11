#pragma once

#include "rendering_storage.h"
#include "rendering_pass.h"
#include "math/transform_3d.h"
#include "math/projection.h"
#include "math/vector2.h"
#include "math/vector3.h"
#include "resources/texture_atlas.h"

struct DrawItem;

enum
{
    TextureSlotAlbedo = 0,
    TextureSlotNormal,
    TextureSlotRoughness,
    TextureSlotMetallic,
    TextureSlotAO,
    TextureSlotHeight,
};

class RenderingServer
{
private:
    static RenderingServer *singleton;
    RenderingStorage storage;
    std::vector<DrawItem> draw_items;

    RID default_material = 0;
    RID current_camera = 0;
    RID current_scene = 0;

    /// @brief 指令录制
    CommandEncoderHandle encoder;
    /// @brief 帧全局uniform buffer
    GPUBufferHandle frame_uniform_buffer;
    /// @brief 物体共享uniform buffer
    GPUBufferHandle objects_uniform_buffer;
    /// @brief 每个物体 uniform 在 objects_uniform_buffer 中的跨度
    uint32_t object_uniform_stride = 0;
    /// @brief objects_uniform_buffer 能容纳的最大物体数量。
    uint32_t max_object_count = 0;

    /// @brief 帧全局和物体uniform buffer绑定组
    BindGroupHandle frame_obj_bind_group;
    /// @brief 物体和帧全局信息的bindGroup布局
    BindGroupLayoutHandle frame_objects_layout;
    /// @brief 主渲染管线的材质bindGroup布局
    BindGroupLayoutHandle material_layout;

    // G-Buffer

    /// @brief g-buffer position
    TextureHandle g_position;
    TextureViewHandle g_position_view;
    /// @brief g-buffer normal
    TextureHandle g_normal;
    TextureViewHandle g_normal_view;
    /// @brief g-buffer metallic and roughness
    TextureHandle g_metallic_roughness;
    TextureViewHandle g_metallic_roughness_view;
    /// @brief g-buffer albedo
    TextureHandle g_albedo;
    TextureViewHandle g_albedo_view;
    /// @brief G-Buffer 绑定组
    BindGroupHandle gbuffer_bind_group;
    /// @brief G-Buffer 绑定组布局
    BindGroupLayoutHandle gbuffer_bg_layout;
    /// @brief G-Buffer Sampler
    SamplerHandle gbuffer_sampler;
    /// @brief g-buffer depth输出
    TextureHandle g_depth_texture;
    /// @brief g-buffer
    TextureViewHandle g_depth_view;
    /// @brief g-buffer SSAO
    TextureHandle g_ssao;
    /// @brief g-buffer SSAO View
    TextureViewHandle g_ssao_view;

    // Lights

    /// @brief 灯光uniform buffer空闲idx
    std::vector<bool> light_uniform_indices;
    /// @brief 灯光uniform buffer
    GPUBufferHandle lights_buffer; 
    /// @brief 灯光uninform buffer是否需要同步
    bool lights_buffer_dirty = false;
    /// @brief 灯光深度图atlas
    TextureAtlas lights_depth_atlas;
    /// @brief 阴影uniform buffer
    GPUBufferHandle shadow_uniform_buffer;
    /// @brief 阴影uniform在buffer中的跨度（按 minUniformBufferOffsetAlignment 对齐）
    uint32_t shadow_uniform_stride = 0;
    /// @brief 阴影uniform绑定组布局
    BindGroupLayoutHandle shadow_layout;
    /// @brief 阴影uniform绑定组
    BindGroupHandle shadow_bind_group;

    RenderingPass *depth_pass = nullptr;
    RenderingPass *main_pass = nullptr;
    RenderingPass *gbuffer_pass = nullptr;
    RenderingPass *ssao_pass = nullptr;
public:
    static void create_singleton();
    static void destroy_singletone();
    static RenderingServer *get_singleton() { return singleton; }

    bool init();
    bool init_default_resources();
    bool init_gbuffer_resources();
    bool init_frame_object_uniforms();
    bool init_lights_resources();
    RenderPassContext get_pass_context() const;

    void resize(uint32_t width, uint32_t height);

    void destroy();

    // 场景资源

    RID create_scene();
    void set_scene_env(RID scene, RID env);
    void set_scene_main_camera(RID scene, RID camera);

    // 世界环境

    RID create_environment();
    void set_environment_ambient_light(RID env, const Color &color, float strength);
    void set_environment_skybox(RID env, RID skybox);
    /// @brief 创建天空盒
    /// @return RID
    RID create_skybox();
    /// @brief 设置立方体贴图天空盒
    /// @param skybox RID
    /// @param width 宽
    /// @param height 高
    /// @param channels 通道数
    /// @param pixels 打包后的像素数据，一共6张贴图按+x,-x,+y,-y,+z,-z顺序打包
    /// @param srgb 是否sRGB
    void set_skybox_cubemap(RID skybox,
                            uint32_t width, uint32_t height,
                            uint8_t channels,
                            const std::vector<uint8_t> &pixels,
                            bool srgb,
                            bool linear_filter);

    // 网格体资源

    /// @brief 创建渲染端网格体资源
    /// @return RID
    RID create_mesh();
    /// @brief 向网格体增加表面，表面用来区分同一网格体的不同材质的部分
    /// @param mesh RID
    /// @param material RID
    /// @param vertices 顶点集合
    /// @param normals 顶点法线集合
    /// @param uvs 顶点uv集合
    /// @param tangents 顶点切线集合
    /// @param bitangents 顶点副切线集合
    /// @param indices 面顶点索引
    void add_mesh_surface(
        RID mesh,
        RID material,
        const std::vector<Vector3> &vertices,
        const std::vector<Vector3> &normals,
        const std::vector<Vector2> &uvs,
        const std::vector<Vector3> &tangents,
        const std::vector<Vector3> &bitangents,
        const std::vector<uint32_t> &indices);
    /// @brief 释放网格体资源
    /// @param mesh RID
    void free_mesh(RID mesh);

    // 渲染实例资源

    /// @brief 创建渲染实例，一个实例下一个网格体，实例用来维护物体的transform、可见性和所属场景
    /// @return RID
    RID create_instance();
    /// @brief 绑定网格体与实例
    /// @param instance 实例RID
    /// @param mesh 网格体资源RID
    void set_instance_mesh(RID instance, RID mesh);
    /// @brief 设置实例的transform
    /// @param instance RID
    /// @param transform global transform
    void set_instance_transform(RID instance, const Transform3D &transform);
    /// @brief 设置实例所属场景
    /// @param instance RID
    /// @param scene 场景RID
    void set_instance_scene(RID instance, RID scene);
    /// @brief 设置实例可见性
    /// @param instance RID
    /// @param visible 是否可见
    void set_instance_visible(RID instance, bool visible);
    /// @brief 设置实例的override材质，在mesh没有材质时回退到override材质，如果两者都没有，回退到默认材质
    /// @param instance RID
    /// @param material 材质RID
    void set_instance_override_material(RID instance, RID material);

    // 材质资源

    /// @brief 创建材质资源
    /// @return RID
    RID create_material();
    RID create_material_with_texture(const std::vector<RID> &texture_slots, int32_t slot_mask);
    /// @brief 设置基础色
    /// @param mat RID
    /// @param color 颜色
    void set_material_albedo(RID mat, const Color &color);
    /// @brief 设置粗糙度
    /// @param mat RID
    /// @param roughness 粗糙度 0.01~1.0
    void set_material_roughness(RID mat, float roughness);
    /// @brief 设置金属度
    /// @param mat RID
    /// @param metallic 金属度 0~1
    void set_material_metallic(RID mat, float metallic);
    /// @brief 设置材质纹理
    /// @param mat RID
    /// @param slot 纹理槽
    /// @param texture 图片纹理资源 RID
    void set_material_texture(RID mat, uint8_t slot, RID texture);
    /// @brief 设置材质的缩放
    /// @param mat RID
    /// @param uv_scale uv缩放
    /// @param parallax_scale 视差缩放
    /// @param parallax_flip 视差深度/高度翻转
    void set_material_scales(RID mat, const Vector2 &uv_scale, float parallax_scale, bool parallax_flip);
    /// @brief 设置法线贴图强度
    /// @param mat RID
    /// @param normal_scale 法线 XY 缩放
    void set_material_normal_scale(RID mat, float normal_scale);
    /// @brief 设置 AO 强度
    /// @param mat RID
    /// @param ao_strength AO 混合强度 0~1
    void set_material_ao_strength(RID mat, float ao_strength);
    /// @brief 释放材质数据
    /// @param mat RID
    void free_material(const RID mat);

    // 纹理资源

    /// @brief 创建图像纹理资源
    /// @return RID
    RID create_texture();
    /// @brief 上传图像数据到图像纹理
    /// @param texture RID
    /// @param width 宽
    /// @param height 高
    /// @param channels 颜色通道数
    /// @param pixels 像素点集合
    /// @param srgb 是否是sRGB
    /// @param repeat 是否重复
    /// @param linear_filter 线性过滤
    /// @param gen_mipmap 生成MIPMAP
    void set_texture_image(
        RID texture,
        uint32_t width, uint32_t height,
        uint8_t channels,
        const std::vector<uint8_t> &pixels,
        bool srgb,
        bool repeat,
        bool linear_filter,
        bool gen_mipmap);

    /// @brief 创建 2D 纹理
    RID create_texture_2d(uint32_t width, uint32_t height, uint8_t channels, bool srgb, bool mipmap=false);
    RID create_texture_3d(uint32_t width, uint32_t height, uint8_t channels, bool srgb, bool mipmap=false);
    /// @brief 设置纹理采样
    /// @param texture
    /// @param repeat
    /// @param linear_filter
    void set_texture_sampler(RID texture, bool repeat, bool linear_filter);
    void write_texture(RID texture, uint8_t layer, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const std::vector<uint8_t> &pixels);
    /// @brief 由已上传的 mip 0 生成完整 mip 链；创建时未请求 mipmap 或只有一层时为空操作。
    void generate_texture_mipmap(RID texture);
    void free_texture(RID texture);

    // 相机资源

    /// @brief 创建相机资源
    /// @return RID
    RID create_camera();
    /// @brief 设置相机transform，仅旋转和位移有效
    /// @param camera RID
    /// @param transform global transform
    void set_camera_transform(RID camera, const Transform3D &transform);
    /// @brief 设置相机为视角投影
    /// @param camera RID
    /// @param fovy y轴fov
    /// @param aspect 宽高比
    /// @param  近平面
    /// @param  远平面
    void set_camera_perspective(RID camera, real_t fovy, real_t aspect, real_t near, real_t far);
    /// @brief 设置相机为正交投影
    /// @param camera RID
    /// @param left 左边界
    /// @param right 右边界
    /// @param bottom 下边界
    /// @param top 上边界
    /// @param  近平面
    /// @param  远平面
    void set_camera_orthogonal(RID camera, real_t left, real_t right, real_t bottom, real_t top, real_t near, real_t far);

    // 灯光资源

    RID create_light();
    void set_light_transform(RID light, const Transform3D &transform);
    void set_light_color(RID light, const Color &color);
    void set_light_type(RID light, uint32_t type);
    void set_light_scene(RID light, RID scene);
    void set_light_cast_shadow(RID light, bool shadow);
    void set_light_temperature(RID light, float temperature);
    void set_light_direction(RID light, const Vector3 &direction);
    void set_light_distance(RID light, float distance);
    /// @brief 设置灯光强度
    /// @param light RID
    /// @param intensity 强度，>=0
    void set_light_intensity(RID light, float intensity);
    void free_light(RID light);

    void free(RID rid);
    void sync(); // 同步指令
    void draw(); // 渲染指令
};

inline RenderingServer *RenderingServer::singleton;