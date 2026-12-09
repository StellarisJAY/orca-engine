#include "rendering_server.h"
#include "rendering_uniforms.h"
#include "shader_loader.h"
#include "rendering_pass.h"

namespace
{
    void init_shaders(ShaderHandle &main_vertex_shader, ShaderHandle &main_fragment_shader)
    {
        auto rendering_device = RenderingDeviceRefactor::get_singleton();
        // 加载内置shader
        const auto shader_binary_source = ShaderLoader::load_spirv("builtin-deferred");
        if (!shader_binary_source.is_valid())
        {
            throw std::runtime_error("unable to load shader sources");
        }

        // 全屏三角形顶点位置由 gl_VertexIndex 生成，main 管线不声明任何顶点输入，
        // 因此这里不再构造 BufferLayout。

        ShaderModuleDesc vertex_desc;
        vertex_desc.type = ShaderType::VERTEX;
        vertex_desc.source_kind = ShaderSourceKind::SPIRV;
        vertex_desc.source = std::string(reinterpret_cast<const char *>(shader_binary_source.vertex.data()), shader_binary_source.vertex.size());
        main_vertex_shader = rendering_device->create_shader_module(vertex_desc);

        ShaderModuleDesc frag_desc;
        frag_desc.type = ShaderType::FRAGMENT;
        frag_desc.source_kind = ShaderSourceKind::SPIRV;
        frag_desc.source = std::string(reinterpret_cast<const char *>(shader_binary_source.fragment.data()), shader_binary_source.fragment.size());
        main_fragment_shader = rendering_device->create_shader_module(frag_desc);
    }
}

void RenderingDeferredPass::init(const RenderPassContext &context)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();

    // 阴影 atlas 使用比较采样器：shader 里声明为 sampler2DShadow，由硬件执行
    SamplerDesc depthmap_sampler_desc;
    depthmap_sampler_desc.address_u = AddressMode::ClampToEdge;
    depthmap_sampler_desc.address_v = AddressMode::ClampToEdge;
    depthmap_sampler_desc.address_w = AddressMode::ClampToEdge;
    depthmap_sampler_desc.mag_filter = FilterMode::Nearest;
    depthmap_sampler_desc.min_filter = FilterMode::Nearest;
    depthmap_sampler_desc.mipmap_filter = FilterMode::Nearest;
    depthmap_sampler_desc.compare_enable = true;
    depthmap_sampler_desc.compare_op = CompareFunction::LessEqual;
    depthmap_sampler = rendering_device->create_sampler(depthmap_sampler_desc);

    // 灯光bindGroup
    BindGroupDesc lights_bg_desc;
    lights_bg_desc.label = "main-lights";
    lights_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = {
            .type = BindingType::UniformBuffer,
            .buffer = context.lights_buffer,
        },
    });
    // 灯光深度图
    lights_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 1,
        .resource = {
            .type = BindingType::DepthTexture,
            .texture_view = context.lights_depthmap_atlas,
            .sampler = depthmap_sampler,
        },
    });
    BindGroupLayoutDesc lights_layout;
    lights_layout.label = "main-lights";
    lights_layout.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::UniformBuffer,
    });
    // 灯光深度图
    lights_layout.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 1,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::DepthTexture,
    });
    lights_bg_layout = rendering_device->create_bind_group_layout(lights_layout);
    lights_bg_desc.layout = lights_bg_layout;
    lights_bind_group = rendering_device->create_bind_group(lights_bg_desc);

    RenderPipelineDesc pipeline_desc;
    pipeline_desc.label = "main-pipeline";

    init_shaders(main_vertex_shader, main_fragment_shader);
    pipeline_desc.vertex.module = main_vertex_shader;
    // 延迟渲染：只画一个全屏三角形，没有顶点缓冲。

    pipeline_desc.fragment.module = main_fragment_shader;
    // 用交换链的像素格式
    pipeline_desc.fragment.targets.emplace_back(ColorTargetState{
        .format = rendering_device->get_swapchain_format(),
    });
    // 全屏三角形覆盖整屏，不能做背面剔除。
    pipeline_desc.primitive.cull_mode = Primitive::CullMode::None;
    pipeline_desc.primitive.front_face = Primitive::FrontFace::CCW;
    pipeline_desc.primitive.topology = Primitive::Topology::TriangleList;
    // 延迟光照不再需要深度：三角形放在近平面，深度测试始终通过且不写深度。
    // 但默认帧缓冲的 render pass 带有深度附件，管线仍必须声明匹配的深度格式。
    pipeline_desc.depth_stencil.depth_compare = CompareFunction::Always;
    pipeline_desc.depth_stencil.depth_write_enabled = false;
    // 用交换链的深度格式
    pipeline_desc.depth_stencil.format = rendering_device->get_swapchain_depth_format();
    // 管线布局
    PipelineLayoutDesc pipeline_layout_desc;
    pipeline_layout_desc.label = "main";
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.frame_objects_layout);
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.material_layout);
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.gbuffer_bg_layout);
    pipeline_layout_desc.bind_group_layouts.emplace_back(lights_bg_layout);

    main_pipeline_layout = rendering_device->create_pipeline_layout(pipeline_layout_desc);
    pipeline_desc.pipeline_layout = main_pipeline_layout;
    main_pipeline = rendering_device->create_render_pipeline(pipeline_desc);
}

void RenderingDeferredPass::process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();

    uint32_t viewport_w, viewport_h;
    rendering_device->get_swapchain_size(viewport_w, viewport_h);
    RenderPassDesc pass_desc;
    pass_desc.label = "main";
    pass_desc.width = viewport_w;
    pass_desc.height = viewport_h;
    // 不设置attachment的view，输出到交换链
    pass_desc.color_attachments.emplace_back(ColorAttachmentDesc{
        .clear_color = {0.5, 0.5, 0.5},
    });
    pass_desc.depth_attachments.emplace_back(DepthAttachmentDesc{
        .clear_depth = 1.0});

    // 开始render pass，绑定渲染管线
    const auto render_pass = rendering_device->encoder_begin_render_pass(context.encoder, pass_desc);
    rendering_device->pass_set_pipeline(render_pass, main_pipeline);
    rendering_device->pass_set_viewport(render_pass, 0, 0, viewport_w, viewport_h, 0, 1.0);
    // set 0 只用到帧全局 uniform；布局里的物体 uniform 带动态偏移，这里统一给 0。
    const uint32_t dynamic_offset = 0;
    rendering_device->pass_set_bind_group(render_pass, 0, context.frame_obj_bind_group, &dynamic_offset, 1);
    // 延迟渲染的输入：g-buffer 与灯光数据。
    rendering_device->pass_set_bind_group(render_pass, 2, context.gbuffer_bind_group);
    rendering_device->pass_set_bind_group(render_pass, 3, lights_bind_group);

    // 只画一个全屏三角形，G-Buffer 里每个像素在这里完成一次光照计算。
    // draw_items 已经由 gbuffer pass 消费，main pass 不再逐物体绘制。
    rendering_device->pass_draw(render_pass, 3, 1, 0);

    rendering_device->pass_end(render_pass);
}

void RenderingDeferredPass::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->destroy_render_pipeline(main_pipeline);
    rendering_device->destroy_pipeline_layout(main_pipeline_layout);
    rendering_device->destroy_bind_group(lights_bind_group);
    rendering_device->destroy_bind_group_layout(lights_bg_layout);
    rendering_device->destroy_sampler(depthmap_sampler);
    rendering_device->destroy_shader_module(main_vertex_shader);
    rendering_device->destroy_shader_module(main_fragment_shader);
}
