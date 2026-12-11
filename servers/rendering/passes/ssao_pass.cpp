#include "rendering_pass.h"
#include "shader_loader.h"
#include "math/vector3.h"
#include "math/vector2.h"
#include <stdexcept>
#include <random>

namespace
{
    constexpr static uint32_t NOISE_SIZE = 16;

    void init_shaders(ShaderHandle &vertex_shader, ShaderHandle &fragment_shader)
    {
        auto rendering_device = RenderingDeviceRefactor::get_singleton();
        // 加载内置shader
        const auto shader_binary_source = ShaderLoader::load_spirv("builtin-ssao");
        if (!shader_binary_source.is_valid())
        {
            throw std::runtime_error("unable to load shader sources");
        }

        ShaderModuleDesc vertex_desc;
        vertex_desc.type = ShaderType::VERTEX;
        vertex_desc.source_kind = ShaderSourceKind::SPIRV;
        vertex_desc.source = std::string(reinterpret_cast<const char *>(shader_binary_source.vertex.data()), shader_binary_source.vertex.size());
        vertex_shader = rendering_device->create_shader_module(vertex_desc);

        ShaderModuleDesc frag_desc;
        frag_desc.type = ShaderType::FRAGMENT;
        frag_desc.source_kind = ShaderSourceKind::SPIRV;
        frag_desc.source = std::string(reinterpret_cast<const char *>(shader_binary_source.fragment.data()), shader_binary_source.fragment.size());
        fragment_shader = rendering_device->create_shader_module(frag_desc);
    }

    /// @brief 生成半球体内的SSAO采样点，以法线为+z
    GPUBufferHandle generate_sample_positions()
    {
        SSAOUniforms uniforms;
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> distrib_xy(-1.0, 1.0);
        std::uniform_real_distribution<> distrib_z(0.0, 1.0); // 半球体，z>0

        for (uint32_t i = 0; i < SSAO_SAMPLES; i++)
        {
            const real_t x = static_cast<real_t>(distrib_xy(gen));
            const real_t y = static_cast<real_t>(distrib_xy(gen));
            const real_t z = static_cast<real_t>(distrib_z(gen));
            Vector3 point(x,y,z);
            // 归一化到球面上，再随机长度到半球体内
            point.normalize();
            const real_t length = static_cast<real_t>(distrib_z(gen));
            point *= length;
            uniforms.kernels[i*4+0] = point.x;
            uniforms.kernels[i*4+1] = point.y;
            uniforms.kernels[i*4+2] = point.z;
            uniforms.kernels[i*4+3] = 1.0;
        }

        // 创建uniform buffer并写入
        auto rendering_device = RenderingDeviceRefactor::get_singleton();
        GPUBufferDesc desc;
        desc.label = "ssao-uniform";
        desc.usage = GPUBufferUsage::COPY_DST | GPUBufferUsage::UNIFORM;
        desc.size = sizeof(SSAOUniforms);
        auto buffer = rendering_device->create_buffer(desc);
        
        rendering_device->queue_write_buffer(buffer, 0, &uniforms, sizeof(SSAOUniforms));
        
        return buffer;
    }

    /// @brief 生成TBN随机噪声
    /// @return 
    TextureHandle generate_tbn_noise()
    {
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<> distrib_xy(-1.0, 1.0);
        std::vector<real_t> noise_data;

        for(uint32_t i = 0; i < NOISE_SIZE; i++)
        {
            const real_t x = static_cast<real_t>(distrib_xy(gen));
            const real_t y = static_cast<real_t>(distrib_xy(gen));
            Vector2 vec(x, y);
            vec.normalized();
            noise_data.push_back(x);
            noise_data.push_back(y);
            noise_data.push_back(0.0);
            noise_data.push_back(0.0);
        }

        auto rendering_device = RenderingDeviceRefactor::get_singleton();
        TextureDescRefactor desc;
        desc.width = 4;
        desc.height = 4;
        desc.label = "ssao-tbn-noise";
        desc.usage = TextureUsage::COPY_DST | TextureUsage::TEXTURE_BINDING;
        desc.format = Format::RGBA32Float;
        auto noise_texture = rendering_device->create_texture(desc);

        TextureWriteDesc write_desc;
        write_desc.data = noise_data.data();
        write_desc.data_size = sizeof(real_t) * 4 * 16;
        write_desc.width = 4;
        write_desc.height = 4;
        write_desc.mip_level = 0;
        rendering_device->queue_write_texture(noise_texture, write_desc);

        return noise_texture;
    }
}

void RenderingSSAOPass::init(const RenderPassContext &context)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    // SSAO 采样点uniform
    uniform_buffer = generate_sample_positions();

    // SSAO TBN 生成噪声
    noise = generate_tbn_noise();
    noise_view = rendering_device->create_texture_view(noise, TextureViewDesc{.aspect = TextureAspect::Color});

    // 加载shader
    init_shaders(vertex_shader, fragment_shader);
    
    PipelineLayoutDesc pipeline_layout_desc;
    RenderPipelineDesc pipeline_desc;
    pipeline_desc.label = "ssao-pipeline";
    pipeline_desc.vertex.module = vertex_shader;
    pipeline_desc.fragment.module = fragment_shader;
    // 输出SSAO因子float
    pipeline_desc.fragment.targets.emplace_back(ColorTargetState{
        .format = Format::R16Float,
    });

    BindGroupDesc bind_group_desc;
    BindGroupLayoutDesc bind_group_layout_desc;

    // normal gbuffer
    SamplerDesc gbuffer_sampler_desc;
    gbuffer_sampler_desc.address_u = AddressMode::ClampToEdge;
    gbuffer_sampler_desc.address_v = AddressMode::ClampToEdge;
    gbuffer_sampler_desc.address_w = AddressMode::ClampToEdge;
    gbuffer_sampler_desc.min_filter = FilterMode::Nearest;
    gbuffer_sampler_desc.mag_filter = FilterMode::Nearest;
    gbuffer_sampler = rendering_device->create_sampler(gbuffer_sampler_desc);
    
    bind_group_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Texture2D,
    });
    bind_group_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = BindingResource{
            .type = BindingType::Texture2D,
            .texture_view = context.g_normal,
            .sampler = gbuffer_sampler,
        },
    });

    // depth gbuffer
    SamplerDesc depth_sampler_desc;
    depth_sampler = rendering_device->create_sampler(depth_sampler_desc);
    bind_group_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 1,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::DepthTexture,
    });
    bind_group_desc.entries.emplace_back(BindGroupEntry{
        .binding = 1,
        .resource = BindingResource{
            .type = BindingType::DepthTexture,
            .texture_view = context.g_depth_view,
            .sampler = depth_sampler,
        },
    });

    // uniform buffer
    bind_group_desc.entries.emplace_back(BindGroupEntry{
        .binding = 2,
        .resource = BindingResource{
            .type = BindingType::UniformBuffer,
            .buffer = uniform_buffer,
        },
    });
    bind_group_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 2,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::UniformBuffer,
    });

    // noise
    SamplerDesc noise_sampler_desc;
    noise_sampler_desc.address_u = AddressMode::Repeat;
    noise_sampler_desc.address_v = AddressMode::Repeat;
    noise_sampler_desc.address_w = AddressMode::Repeat;
    noise_sampler = rendering_device->create_sampler(noise_sampler_desc);
    bind_group_desc.entries.emplace_back(BindGroupEntry{
        .binding = 3,
        .resource = BindingResource{
            .type = BindingType::Texture2D,
            .texture_view = noise_view,
            .sampler = noise_sampler,
        },
    });
    bind_group_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 3,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Texture2D,
    });

    // gbuffer position
    bind_group_layout_desc.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 4,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Texture2D,
    });
    bind_group_desc.entries.emplace_back(BindGroupEntry{
        .binding = 4,
        .resource = BindingResource{
            .type = BindingType::Texture2D,
            .texture_view = context.g_position,
            .sampler = gbuffer_sampler,
        },
    });

    bind_group_layout = rendering_device->create_bind_group_layout(bind_group_layout_desc);
    bind_group_desc.layout = bind_group_layout;
    bind_group = rendering_device->create_bind_group(bind_group_desc);

    // group=0 frame uniforms
    pipeline_layout_desc.bind_group_layouts.emplace_back(context.frame_objects_layout);
    // group=1 gbuffers and ssao uniforms
    pipeline_layout_desc.bind_group_layouts.emplace_back(bind_group_layout);

    pipeline_layout = rendering_device->create_pipeline_layout(pipeline_layout_desc);
    pipeline_desc.pipeline_layout = pipeline_layout;
    pipeline = rendering_device->create_render_pipeline(pipeline_desc);
}

void RenderingSSAOPass::process(const RenderPassContext &context,
                                const std::vector<DrawItem> &draw_items,
                                void *custom_data)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    uint32_t w, h;
    rendering_device->get_swapchain_size(w, h);

    RenderPassDesc desc;
    desc.width = w;
    desc.height = h;
    desc.color_attachments.emplace_back(ColorAttachmentDesc{
        .view = context.g_ssao,
        .clear_color = {0, 0, 0, 0},
    });

    auto render_pass = rendering_device->encoder_begin_render_pass(context.encoder, desc);
    rendering_device->pass_set_pipeline(render_pass, pipeline);
    // 因为没有物体，此处动态偏移固定0
    const uint32_t dynamic_offset = 0;
    rendering_device->pass_set_bind_group(render_pass, 0, context.frame_obj_bind_group, &dynamic_offset, 1);
    rendering_device->pass_set_bind_group(render_pass, 1, bind_group);
    rendering_device->pass_set_viewport(render_pass, 0, 0, static_cast<float>(w), static_cast<float>(h));
    rendering_device->pass_draw(render_pass, 3);
    rendering_device->pass_end(render_pass);
}

void RenderingSSAOPass::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->destroy_render_pipeline(pipeline);
    rendering_device->destroy_pipeline_layout(pipeline_layout);
    rendering_device->destroy_bind_group(bind_group);
    rendering_device->destroy_bind_group_layout(bind_group_layout);
    rendering_device->destroy_sampler(depth_sampler);
    rendering_device->destroy_sampler(gbuffer_sampler);
    rendering_device->destroy_sampler(noise_sampler);
    rendering_device->destroy_buffer(uniform_buffer);
    rendering_device->destroy_texture_view(noise_view);
    rendering_device->destroy_texture(noise);
    rendering_device->destroy_shader_module(vertex_shader);
    rendering_device->destroy_shader_module(fragment_shader);
}
