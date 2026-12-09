#pragma once
#include "rendering_device_refactor.h"
#include "rendering_uniforms.h"

class RenderingServer;
struct DrawItem;

/// @brief 多个render pass共享的上下文
struct RenderPassContext
{
    /// @brief 指令录制
    CommandEncoderHandle encoder;
    /// @brief 帧全局uniform buffer
    GPUBufferHandle frame_uniform_buffer;
    /// @brief 物体共享uniform buffer
    GPUBufferHandle objects_uniform_buffer;
    /// @brief 帧全局和物体uniform buffer绑定组
    BindGroupHandle frame_obj_bind_group;
    /// @brief 物体和帧全局信息的bindGroup布局
    BindGroupLayoutHandle frame_objects_layout;
    /// @brief 主渲染管线的材质bindGroup布局
    BindGroupLayoutHandle material_layout;
    /// @brief 物体uniform的数据跨度
    uint32_t object_uniform_stride = 0;

    // G-Buffer
    
    /// @brief G-Buffer 绑定组
    BindGroupHandle gbuffer_bind_group;
    /// @brief G-Buffer 绑定组布局
    BindGroupLayoutHandle gbuffer_bg_layout;
    /// @brief g-buffer position
    TextureViewHandle g_position;
    /// @brief g-buffer normal
    TextureViewHandle g_normal;
    /// @brief g-buffer metallic and roughness
    TextureViewHandle g_metallic_roughness;
    /// @brief g-buffer albedo
    TextureViewHandle g_albedo;
    /// @brief g-buffer depth view
    TextureViewHandle g_depth_view;
    /// @brief g-buffer SSAO
    TextureViewHandle g_ssao;

    // Lights

    /// @brief 灯光uniform buffer
    GPUBufferHandle lights_buffer;
    /// @brief 灯光深度图atlas
    TextureViewHandle lights_depthmap_atlas;
    /// @brief 阴影uniform buffer
    GPUBufferHandle shadow_uniform_buffer;
    /// @brief 阴影uniform绑定组
    BindGroupHandle shadow_bind_group;
    /// @brief 阴影uniform绑定组布局
    BindGroupLayoutHandle shadow_layout;
    /// @brief 单个阴影uniform在buffer中的跨度
    uint32_t shadow_uniform_stride = 0;
};

class RenderingPass
{
public:
    virtual void init(const RenderPassContext &context) = 0;
    virtual void process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data) = 0;
    virtual void destroy() = 0;
};

/// @brief 延迟渲染
/// @brief 处理灯光和PBR光照
class RenderingDeferredPass: public RenderingPass
{
public:
    void init(const RenderPassContext &context) override;
    void process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data) override;
    void destroy() override;
private:
    PipelineLayoutHandle main_pipeline_layout;
    RenderPipelineHandle main_pipeline;
    ShaderHandle main_vertex_shader;
    ShaderHandle main_fragment_shader;
    /// @brief 主渲染管线，灯光bindGroup布局
    BindGroupLayoutHandle lights_bg_layout;
    /// @brief 灯光bindgroup
    BindGroupHandle lights_bind_group;
    /// @brief 灯光深度图采样
    SamplerHandle depthmap_sampler;
};

struct DepthMapPassData
{
    uint32_t light_viewport_x = 0;
    uint32_t light_viewport_y = 0;
    /// @brief 当前灯光阴影uniform在 shadow buffer 中的动态偏移
    uint32_t shadow_uniform_offset = 0;
    /// @brief 是否清空整个阴影 atlas（只有本帧第一个阴影灯光需要）
    bool clear_atlas = true;
};

/// @brief 深度图渲染
/// @brief 渲染有阴影灯光的深度图
class RenderingDepthMapPass: public RenderingPass
{
public:
    void init(const RenderPassContext &context) override;
    void process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data) override;
    void destroy() override;
private:
    PipelineLayoutHandle pipeline_layout;
    RenderPipelineHandle depthmap_pipeline;
    ShaderHandle vertex_shader;
    ShaderHandle fragment_shader;
};

/// @brief GBuffer渲染
/// @brief 延迟渲染前置
class RenderingGBufferPass: public RenderingPass
{
public:
    void init(const RenderPassContext &context) override;
    void process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data) override;
    void destroy() override;
private:
    PipelineLayoutHandle pipeline_layout;
    RenderPipelineHandle pipeline;
    ShaderHandle vertex_shader;
    ShaderHandle fragment_shader;
};

/// @brief SSAO渲染路径
/// @brief 输入：gbuffer 法线和深度;
/// @brief 输出：gbuffer SSAO因子
class RenderingSSAOPass: public RenderingPass
{
public:
    void init(const RenderPassContext &context) override;
    void process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data) override;
    void destroy() override;
private:
    PipelineLayoutHandle pipeline_layout;
    RenderPipelineHandle pipeline;
    ShaderHandle vertex_shader;
    ShaderHandle fragment_shader;
    BindGroupHandle bind_group;
    BindGroupLayoutHandle bind_group_layout;
    /// @brief gbuffer深度采样
    SamplerHandle depth_sampler;
    /// @brief gbuffer法线采样
    SamplerHandle gbuffer_sampler;
    /// @brief uniform buffer
    GPUBufferHandle uniform_buffer;
    /// @brief TBN生成噪声纹理
    TextureHandle noise;
    /// @brief TBN生成噪声纹理view
    TextureViewHandle noise_view;
    SamplerHandle noise_sampler;
};