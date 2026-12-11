#include "rendering_server.h"
#include "rendering_uniforms.h"
#include "rendering_pass.h"
#include "os/memory.h"

bool RenderingServer::init()
{
    auto rendering_device = RenderingDevice::get_singleton();

    // bindGroup layout：材质和纹理
    BindGroupLayoutDesc group1_desc;
    group1_desc.label = "material";
    // binding(0) 材质uniforms
    group1_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::UniformBuffer,
    });
    // binding(1) 材质纹理sampler
    group1_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 1,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Sampler,
    });
    // binding(2~7) 材质纹理槽
    //
    // 用 SampledImage2D（Vulkan SAMPLED_IMAGE）而不是组合的 Texture2D：材质 shader 按
    // `uniform texture2D` + `sampler2D(texture, material_sampler)` 的分离写法采样，
    // 采样器统一由 binding(1) 的 Sampler 提供。
    for (uint32_t slot = 0; slot < 6; slot++)
    {
        group1_desc.entries.emplace_back(BindGroupLayoutEntry{
            .binding = slot + 2,
            .visibility = ShaderStage::FRAGMENT,
            .type = BindingType::SampledImage2D,
        });
    }
    material_layout = rendering_device->create_bind_group_layout(group1_desc);

    if (!init_frame_object_uniforms())
        return false;
    if (!init_gbuffer_resources())
        return false;
    if (!init_lights_resources())
        return false;
    if (!init_default_resources())
        return false;

    RenderPassContext context;
    context.frame_obj_bind_group = frame_obj_bind_group;
    context.frame_uniform_buffer = frame_uniform_buffer;
    context.frame_objects_layout = frame_objects_layout;
    context.objects_uniform_buffer = objects_uniform_buffer;
    context.material_layout = material_layout;
    
    context.g_position = g_position_view;
    context.g_normal = g_normal_view;
    context.g_metallic_roughness = g_metallic_roughness_view;
    context.gbuffer_bg_layout = gbuffer_bg_layout;
    context.gbuffer_bind_group = gbuffer_bind_group;
    context.g_depth_view = g_depth_view;

    context.lights_buffer = lights_buffer;
    context.shadow_uniform_buffer = shadow_uniform_buffer;
    context.shadow_bind_group = shadow_bind_group;
    context.shadow_layout = shadow_layout;
    context.shadow_uniform_stride = shadow_uniform_stride;
    context.lights_depthmap_atlas = lights_depth_atlas.get_texture_view();

    depth_pass = memnew(RenderingDepthMapPass);
    depth_pass->init(context);

    main_pass = memnew(RenderingDeferredPass);
    main_pass->init(context);

    gbuffer_pass = memnew(RenderingGBufferPass);
    gbuffer_pass->init(context);

    ssao_pass = memnew(RenderingSSAOPass);
    ssao_pass->init(context);
    
    return true;
}

/// @brief 初始化默认资源
/// @return
bool RenderingServer::init_default_resources()
{
    return true;
}

/// @brief 创建延迟渲染gbuffer共用资源
/// @return
bool RenderingServer::init_gbuffer_resources()
{
    auto rendering_device = RenderingDevice::get_singleton();
    uint32_t scr_width, scr_height;
    rendering_device->get_swapchain_size(scr_width, scr_height);

    // g-buffer 输出深度图
    g_depth_texture = rendering_device->create_texture(TextureDesc{
        .dim = TextureDimension::Texture2D,
        .format = rendering_device->get_swapchain_depth_format(),
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::TEXTURE_BINDING | TextureUsage::RENDER_ATTACHMENT,
    });
    g_depth_view = rendering_device->create_texture_view(g_depth_texture, TextureViewDesc{
        .dim = TextureViewDimension::Texture2D,
        .aspect = TextureAspect::DepthOnly,
    });

    // 相同的纹理参数：屏幕输出宽高作为纹理宽高
    TextureDesc texture_desc{
        .dim = TextureDimension::Texture2D,
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING,
    };

    TextureViewDesc texture_view_desc{
        .dim = TextureViewDimension::Texture2D,
        .aspect = TextureAspect::Color,
    };

    // g-buffer Position
    texture_desc.format = Format::RGBA16Float;
    g_position = rendering_device->create_texture(texture_desc);
    g_position_view = rendering_device->create_texture_view(g_position, texture_view_desc);

    // g-buffer Normal
    texture_desc.format = Format::RGBA16Float;
    g_normal = rendering_device->create_texture(texture_desc);
    g_normal_view = rendering_device->create_texture_view(g_normal, texture_view_desc);

    // g-buffer Metallic Roughness
    texture_desc.format = Format::RG8Unorm;
    g_metallic_roughness = rendering_device->create_texture(texture_desc);
    g_metallic_roughness_view = rendering_device->create_texture_view(g_metallic_roughness, texture_view_desc);

    // g-buffer albedo
    texture_desc.format = Format::RGBA8Unorm;
    g_albedo = rendering_device->create_texture(texture_desc);
    g_albedo_view = rendering_device->create_texture_view(g_albedo, texture_view_desc);

    // g-buffer SSAO
    texture_desc.format = Format::R16Float;
    g_ssao = rendering_device->create_texture(texture_desc);
    g_ssao_view = rendering_device->create_texture_view(g_ssao, texture_view_desc);

    BindGroupLayoutDesc gbuffer_layout;
    BindGroupDesc gbuffer_bg_desc;
    gbuffer_bg_desc.label = "main-gbuffer";

    // gbuffer sampler
    gbuffer_sampler = rendering_device->create_sampler(SamplerDesc{});
    gbuffer_layout.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Sampler,
    });
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = BindingResource{
            .type = BindingType::Sampler,
            .sampler = gbuffer_sampler,
        },
    });

    std::array<TextureViewHandle, 5> texture_views = {
        g_position_view, 
        g_normal_view, 
        g_metallic_roughness_view, 
        g_albedo_view,
        g_ssao_view,
    };
    uint32_t slot = 1;
    for (const auto &view : texture_views)
    {
        gbuffer_layout.entries.emplace_back(BindGroupLayoutEntry{
            .binding = slot,
            .visibility = ShaderStage::FRAGMENT,
            .type = BindingType::SampledImage2D,
        });
        gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
            .binding = slot,
            .resource = BindingResource{
                .type = BindingType::SampledImage2D,
                .texture_view = view,
            }});
        slot++;
    }

    gbuffer_bg_layout = rendering_device->create_bind_group_layout(gbuffer_layout);
    if (!gbuffer_bg_layout.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create gbuffer_bg_layout\n");
        return false;
    }
    gbuffer_bg_desc.layout = gbuffer_bg_layout;
    gbuffer_bind_group = rendering_device->create_bind_group(gbuffer_bg_desc);
    if (!gbuffer_bind_group.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create gbuffer_bind_group\n");
        return false;
    }
    return true;
}

bool RenderingServer::init_frame_object_uniforms()
{
    auto rendering_device = RenderingDevice::get_singleton();
    // 创建帧全局uniform buffer
    GPUBufferDesc frame_uniforms_desc;
    frame_uniforms_desc.label = "frame_uniforms";
    frame_uniforms_desc.size = sizeof(FrameUniforms);
    frame_uniforms_desc.usage = GPUBufferUsage::COPY_DST | GPUBufferUsage::UNIFORM;
    frame_uniform_buffer = rendering_device->create_buffer(frame_uniforms_desc);
    if (!frame_uniform_buffer.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create frame_uniform_buffer\n");
        return false;
    }

    // 创建物体uniform buffer，dynamic offsets。
    const uint64_t uniform_alignment =
        std::max<uint64_t>(1, rendering_device->get_min_uniform_buffer_offset_alignment());
    const uint64_t uniform_range = rendering_device->get_max_uniform_buffer_range();
    object_uniform_stride = static_cast<uint32_t>(
        (sizeof(ObjectUniforms) + uniform_alignment - 1) / uniform_alignment * uniform_alignment);
    max_object_count = static_cast<uint32_t>(
        std::min<uint64_t>(1024, uniform_range / object_uniform_stride));
    if (max_object_count == 0)
    {
        std::printf("[ERROR] RenderingServer::init: ObjectUniforms(%zu B, stride %u B) does not fit "
                    "maxUniformBufferRange(%llu B)\n",
                    sizeof(ObjectUniforms), object_uniform_stride,
                    static_cast<unsigned long long>(uniform_range));
        return false;
    }

    GPUBufferDesc objects_uniforms_desc;
    objects_uniforms_desc.label = "objects_uniforms";
    objects_uniforms_desc.size = static_cast<uint64_t>(object_uniform_stride) * max_object_count;
    objects_uniforms_desc.usage = GPUBufferUsage::COPY_DST | GPUBufferUsage::UNIFORM;
    objects_uniform_buffer = rendering_device->create_buffer(objects_uniforms_desc);
    if (!objects_uniform_buffer.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create objects_uniform_buffer\n");
        return false;
    }

    // bindGroup layout： 帧全局uniform和物体uniforms
    BindGroupLayoutDesc group0_desc;
    group0_desc.label = "frame&objects";
    // binding(0) 帧全局uniforms
    group0_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::VERTEX | ShaderStage::FRAGMENT,
        .type = BindingType::UniformBuffer,
    });
    // binding(1) 物体uniforms
    group0_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 1,
        .visibility = ShaderStage::VERTEX | ShaderStage::FRAGMENT,
        .type = BindingType::UniformBuffer,
        .name = "object",
        .min_binding_size = 0,
        .has_dynamic_offset = true,
    });
    frame_objects_layout = rendering_device->create_bind_group_layout(group0_desc);

    // 物体uniform buffer绑定组
    BindGroupDesc frame_obj_bg_desc;
    frame_obj_bg_desc.label = "objects";
    frame_obj_bg_desc.layout = frame_objects_layout;
    frame_obj_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = BindingResource{
            .type = BindingType::UniformBuffer,
            .buffer = frame_uniform_buffer,
            .size = sizeof(FrameUniforms),
        }});
    frame_obj_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 1,
        .resource = BindingResource{
            .type = BindingType::UniformBuffer,
            .buffer = objects_uniform_buffer,
            // 动态 UBO 的 descriptor range 是"单个物体"的字节数，动态偏移负责
            // 指向具体物体。若这里填整块 buffer 大小，range 会超过
            // maxUniformBufferRange（VUID-VkDescriptorBufferInfo-range-00330）。
            .size = sizeof(ObjectUniforms),
        }});
    frame_obj_bind_group = rendering_device->create_bind_group(frame_obj_bg_desc);
    if (!frame_obj_bind_group.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create frame_obj_bind_group\n");
        return false;
    }
    return true;
}

bool RenderingServer::init_lights_resources()
{
    // 灯光uniform buffer
    light_uniform_indices.resize(MAX_LIGHTS);
    std::fill(light_uniform_indices.begin(), light_uniform_indices.end(), false);
    
    auto rendering_device = RenderingDevice::get_singleton();
    GPUBufferDesc desc;
    desc.label = "main-lights-uniform";
    desc.usage = GPUBufferUsage::COPY_DST | GPUBufferUsage::UNIFORM;
    desc.size = sizeof(LightUniforms);
    lights_buffer = rendering_device->create_buffer(desc);

    LightUniforms buffer;
    rendering_device->queue_write_buffer(lights_buffer, 0, &buffer, sizeof(LightUniforms));
    
    // 灯光深度图atlas
    TextureAtlasDesc atlas_desc;
    atlas_desc.format = rendering_device->get_swapchain_depth_format();
    atlas_desc.width = DEPTH_MAP_ATLAS_SIZE;
    atlas_desc.height = DEPTH_MAP_ATLAS_SIZE;
    atlas_desc.entry_width = DEPTH_MAP_W;
    atlas_desc.entry_height = DEPTH_MAP_H;
    lights_depth_atlas.init(atlas_desc);

    // 阴影uniform buffer。每个灯光一份 ShadowUniforms，按动态偏移选取；
    // 与 object uniform 一样按 minUniformBufferOffsetAlignment 对齐后紧密排列。
    const uint64_t shadow_alignment =
        std::max<uint64_t>(1, rendering_device->get_min_uniform_buffer_offset_alignment());
    shadow_uniform_stride = static_cast<uint32_t>(
        (sizeof(ShadowUniforms) + shadow_alignment - 1) / shadow_alignment * shadow_alignment);

    GPUBufferDesc shadow_uniform_desc;
    shadow_uniform_desc.label = "shadow-uniform";
    shadow_uniform_desc.usage = GPUBufferUsage::COPY_DST | GPUBufferUsage::UNIFORM;
    shadow_uniform_desc.size = static_cast<uint64_t>(shadow_uniform_stride) * MAX_LIGHTS;
    shadow_uniform_buffer = rendering_device->create_buffer(shadow_uniform_desc);
    if (!shadow_uniform_buffer.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create shadow_uniform_buffer\n");
        return false;
    }
    std::vector<uint8_t> shadow_zeros(static_cast<size_t>(shadow_uniform_desc.size), 0);
    rendering_device->queue_write_buffer(shadow_uniform_buffer, 0, shadow_zeros.data(), shadow_zeros.size());

    // 阴影uniform绑定组布局：set=1, binding=0，按灯光使用动态偏移
    BindGroupLayoutDesc shadow_layout_desc;
    shadow_layout_desc.label = "shadow";
    shadow_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::VERTEX,
        .type = BindingType::UniformBuffer,
        .name = "shadow",
        .min_binding_size = sizeof(ShadowUniforms),
        .has_dynamic_offset = true,
    });
    shadow_layout = rendering_device->create_bind_group_layout(shadow_layout_desc);
    if (!shadow_layout.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create shadow_layout\n");
        return false;
    }

    BindGroupDesc shadow_bg_desc;
    shadow_bg_desc.label = "shadow";
    shadow_bg_desc.layout = shadow_layout;
    shadow_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = BindingResource{
            .type = BindingType::UniformBuffer,
            .buffer = shadow_uniform_buffer,
            .size = sizeof(ShadowUniforms),
        },
    });
    shadow_bind_group = rendering_device->create_bind_group(shadow_bg_desc);
    if (!shadow_bind_group.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create shadow_bind_group\n");
        return false;
    }

    return true;
}

void RenderingServer::resize(uint32_t width, uint32_t height)
{
    auto rendering_device = RenderingDevice::get_singleton();

    rendering_device->queue_wait_idle();
    // 重建交换链
    rendering_device->resize_swapchain(width, height);
    // gbuffer是交换链大小，需要重建gbuffer
    if(gbuffer_pass)
        gbuffer_pass->destroy();
    rendering_device->destroy_bind_group(gbuffer_bind_group);
    rendering_device->destroy_bind_group_layout(gbuffer_bg_layout);
    rendering_device->destroy_sampler(gbuffer_sampler);
    rendering_device->destroy_texture_view(g_position_view);
    rendering_device->destroy_texture_view(g_normal_view);
    rendering_device->destroy_texture_view(g_metallic_roughness_view);
    rendering_device->destroy_texture_view(g_albedo_view);
    rendering_device->destroy_texture_view(g_depth_view);
    rendering_device->destroy_texture_view(g_ssao_view);
    rendering_device->destroy_texture(g_position);
    rendering_device->destroy_texture(g_normal);
    rendering_device->destroy_texture(g_metallic_roughness);
    rendering_device->destroy_texture(g_albedo);
    rendering_device->destroy_texture(g_depth_texture);
    rendering_device->destroy_texture(g_ssao);
    init_gbuffer_resources();
    
    // SSAO有输出gbuffer，需要重建
    if(ssao_pass)
        ssao_pass->destroy();
    
    // deferred pass引用了gbuffer，需要重建
    if(main_pass)
        main_pass->destroy();
    
    RenderPassContext context;
    context.frame_obj_bind_group = frame_obj_bind_group;
    context.frame_uniform_buffer = frame_uniform_buffer;
    context.frame_objects_layout = frame_objects_layout;
    context.objects_uniform_buffer = objects_uniform_buffer;
    context.material_layout = material_layout;
    
    context.g_position = g_position_view;
    context.g_normal = g_normal_view;
    context.g_metallic_roughness = g_metallic_roughness_view;
    context.gbuffer_bg_layout = gbuffer_bg_layout;
    context.gbuffer_bind_group = gbuffer_bind_group;
    context.g_depth_view = g_depth_view;
    if(gbuffer_pass)
        gbuffer_pass->init(context);
    if(ssao_pass)
        ssao_pass->init(context);
    if(main_pass)
        main_pass->init(context);
}
