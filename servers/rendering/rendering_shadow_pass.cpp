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
    BufferLayout vertex_layout;
    init_depth_map_shaders(vertex_shader, fragment_shader, vertex_layout);
    pipeline_desc.vertex.module = vertex_shader;
    pipeline_desc.vertex.buffers.emplace_back(vertex_layout);
    pipeline_desc.fragment.module = fragment_shader;
    pipeline_desc.fragment.targets.emplace_back(ColorTargetState{
        .format = Format::Depth32Float,
    });
    pipeline_desc.depth_stencil.format = Format::Depth32Float;
    pipeline_desc.depth_stencil.depth_compare = CompareFunction::LessEqual;
    pipeline_desc.depth_stencil.depth_write_enabled = true;

    pipeline_desc.primitive.cull_mode = Primitive::CullMode::Back;
    pipeline_desc.primitive.front_face = Primitive::FrontFace::CCW;
    pipeline_desc.primitive.topology = Primitive::Topology::TriangleList;

    depthmap_pipeline = rendering_device->create_render_pipeline(pipeline_desc);
}

void RenderingDepthMapPass::process(const RenderPassContext &context, const std::vector<DrawItem> &draw_items, void *custom_data)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    const auto light_data = static_cast<LightData*>(custom_data);
    if(!light_data) throw std::runtime_error("missing light data for depth map render pass");

    RenderPassDesc pass_desc;
    pass_desc.width = DEPTH_MAP_W;
    pass_desc.height = DEPTH_MAP_H;
    pass_desc.depth_attachments.emplace_back(DepthAttachmentDesc{
        .view = light_data->depth_map_view,
    });
    auto render_pass = rendering_device->encoder_begin_render_pass(context.encoder, pass_desc);
    rendering_device->pass_set_pipeline(render_pass, depthmap_pipeline);
    rendering_device->pass_set_bind_group(render_pass, 0, context.frame_obj_bind_group);

    rendering_device->pass_end(render_pass);
}

void RenderingDepthMapPass::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    if(depthmap_pipeline.is_valid())
        rendering_device->destroy_render_pipeline(depthmap_pipeline);
    if(vertex_shader.is_valid())
        rendering_device->destroy_shader_module(vertex_shader);
    if(fragment_shader.is_valid())
        rendering_device->destroy_shader_module(fragment_shader);
}