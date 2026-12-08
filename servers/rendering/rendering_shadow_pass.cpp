#include "rendering_server.h"
#include "shader_loader.h"
#include "rendering_pass.h"
#include "rendering_uniforms.h"

namespace
{
    void init_depth_map_shaders(ShaderHandle &vertex_shader, ShaderHandle &fragment_shader, BufferLayout &vertex_layout)
    {
        auto rendering_device = RenderingDeviceRefactor::get_singleton();
        const auto shader_source = ShaderLoader::load_spirv("builtin-depth");
        if (!shader_source.is_valid())
        {
            throw std::runtime_error("unable to load depth map shaders");
        }

        vertex_shader = rendering_device->create_shader_module(ShaderModuleDesc{
            .source = std::string(reinterpret_cast<const char *>(shader_source.vertex.data()), shader_source.vertex.size()),
            .type = ShaderType::VERTEX,
        });

        fragment_shader = rendering_device->create_shader_module(ShaderModuleDesc{
            .source = std::string(reinterpret_cast<const char *>(shader_source.fragment.data()), shader_source.fragment.size()),
            .type = ShaderType::FRAGMENT,
        });

        vertex_layout = BufferLayout{
            .array_stride = sizeof(float) * 14,
        };
        vertex_layout.attributes.emplace_back(BufferLayout::Attribute{
            .shader_location = 0,
            .offset = 0,
            .format = VertexFormat::Float32x3,
        });
    }
}

void RenderingDepthMapPass::init(const RenderPassContext &context)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    RenderPipelineDesc pipeline_desc;
    pipeline_desc.label = "depth-map";
    BufferLayout vertex_layout;
    init_depth_map_shaders(vertex_shader, fragment_shader, vertex_layout);
    pipeline_desc.vertex.module = vertex_shader;
    pipeline_desc.vertex.buffers.emplace_back(vertex_layout);
    pipeline_desc.fragment.module = fragment_shader;
    // 纯深度 pass 不需要颜色目标，但 Vulkan 接口仍要求提供 fragment 模块。
    pipeline_desc.depth_stencil.format = Format::Depth32Float;
    pipeline_desc.depth_stencil.depth_compare = CompareFunction::LessEqual;
    pipeline_desc.depth_stencil.depth_write_enabled = true;

    pipeline_desc.primitive.cull_mode = Primitive::CullMode::Back;
    pipeline_desc.primitive.front_face = Primitive::FrontFace::CCW;
    pipeline_desc.primitive.topology = Primitive::Topology::TriangleList;

    // set 0：帧全局/物体 uniform；set 1：当前灯光的阴影矩阵（动态偏移）
    PipelineLayoutDesc pipeline_layout_desc;
    pipeline_layout_desc.label = "depth-map";
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.frame_objects_layout);
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.shadow_layout);
    pipeline_layout = rendering_device->create_pipeline_layout(pipeline_layout_desc);
    pipeline_desc.pipeline_layout = pipeline_layout;

    depthmap_pipeline = rendering_device->create_render_pipeline(pipeline_desc);
}

void RenderingDepthMapPass::process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    auto data = static_cast<DepthMapPassData*>(custom_data);
    if(!data) throw std::runtime_error("invalid depth pass data");

    RenderPassDesc pass_desc;
    pass_desc.width = DEPTH_MAP_ATLAS_SIZE;
    pass_desc.height = DEPTH_MAP_ATLAS_SIZE;
    pass_desc.depth_attachments.emplace_back(DepthAttachmentDesc{
        .view = context.lights_depthmap_atlas,
        .load_op = data->clear_atlas ? LoadOp::Clear : LoadOp::Load,
        .clear_depth = 1.0,
    });

    auto render_pass = rendering_device->encoder_begin_render_pass(context.encoder, pass_desc);
    rendering_device->pass_set_pipeline(render_pass, depthmap_pipeline);
    rendering_device->pass_set_viewport(render_pass, data->light_viewport_x, data->light_viewport_y, DEPTH_MAP_W, DEPTH_MAP_H);

    // set 1：当前灯光的阴影矩阵，整趟绘制共用同一个动态偏移
    const uint32_t shadow_offset = data->shadow_uniform_offset;
    rendering_device->pass_set_bind_group(render_pass, 1, context.shadow_bind_group, &shadow_offset, 1);

    uint32_t item_idx = 0;
    for(const auto& item : draw_items)
    {
        // set 0 的物体 uniform 按 draw item 使用动态偏移
        const uint32_t object_offset = item_idx * context.object_uniform_stride;
        rendering_device->pass_set_bind_group(render_pass, 0, context.frame_obj_bind_group, &object_offset, 1);
        rendering_device->pass_set_vertex_buffer(render_pass, 0, item.vertex_buffer);
        rendering_device->pass_set_index_buffer(render_pass, item.index_buffer, 0, IndexFormat::Uint32);
        rendering_device->pass_draw_indexed(render_pass, item.index_count);
        ++item_idx;
    }
    rendering_device->pass_end(render_pass);
}

void RenderingDepthMapPass::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    if(depthmap_pipeline.is_valid())
        rendering_device->destroy_render_pipeline(depthmap_pipeline);
    if(pipeline_layout.is_valid())
        rendering_device->destroy_pipeline_layout(pipeline_layout);
    if(vertex_shader.is_valid())
        rendering_device->destroy_shader_module(vertex_shader);
    if(fragment_shader.is_valid())
        rendering_device->destroy_shader_module(fragment_shader);
}