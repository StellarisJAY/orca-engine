#include "rendering_server.h"
#include "rendering_uniforms.h"
#include "os/memory.h"
#include "shader_loader.h"
#include "skybox_cube.h"

#include <algorithm>
#include <cstdio>

void RenderingServer::create_singleton()
{
    if (!singleton)
        singleton = memnew(RenderingServer);
}

void RenderingServer::destroy_singletone()
{
    if (singleton)
    {
        singleton->destroy();
        memdelete(singleton);
    }
}

bool RenderingServer::init()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();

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
    //
    // 注意两处硬限制（之前直接用 1024 * sizeof(ObjectUniforms) = 128 KiB 导致创建失败）：
    //   1. 带 UNIFORM 用途的 VkBuffer 大小不能超过 maxUniformBufferRange
    //      （VUID-VkBufferCreateInfo-size-*；NVIDIA 上是 64 KiB，部分设备只有 16 KiB）；
    //   2. 动态偏移必须按 minUniformBufferOffsetAlignment 对齐。
    // 因此跨度按对齐向上取整，容量按设备上限计算，而不是硬编码物体数量。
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
    // for (uint32_t slot = 0; slot < 6; slot++)
    // {
    //     group1_desc.entries.emplace_back(BindGroupLayoutEntry{
    //         .binding = slot + 2,
    //         .visibility = ShaderStage::FRAGMENT,
    //         .type = BindingType::SampledImage2D,
    //     });
    // }
    material_layout = rendering_device->create_bind_group_layout(group1_desc);

    // TODO
    // bindGroup layout：灯光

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

    uint32_t scr_width, scr_height;
    rendering_device->get_swapchain_size(scr_width, scr_height);

    // g-buffer Position
    g_position = rendering_device->create_texture(TextureDescRefactor{
        .dim = TextureDimension::Texture2D,
        .format = Format::RGBA16Float,
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING,
    });
    g_position_view = rendering_device->create_texture_view(g_position, TextureViewDesc{
                                                                            .dim = TextureViewDimension::Texture2D,
                                                                            .aspect = TextureAspect::Color,
                                                                        });

    // g-buffer Normal
    g_normal = rendering_device->create_texture(TextureDescRefactor{
        .dim = TextureDimension::Texture2D,
        .format = Format::RGBA16Float,
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING,
    });
    g_normal_view = rendering_device->create_texture_view(g_normal, TextureViewDesc{
                                                                        .dim = TextureViewDimension::Texture2D,
                                                                        .aspect = TextureAspect::Color,
                                                                    });

    // g-buffer Metallic Roughness
    g_metallic_roughness = rendering_device->create_texture(TextureDescRefactor{
        .dim = TextureDimension::Texture2D,
        .format = Format::RG8Unorm,
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING,
    });
    g_metallic_roughness_view = rendering_device->create_texture_view(g_metallic_roughness, TextureViewDesc{
                                                                                                .dim = TextureViewDimension::Texture2D,
                                                                                                .aspect = TextureAspect::Color,
                                                                                            });

    g_albedo = rendering_device->create_texture(TextureDescRefactor{
        .dim = TextureDimension::Texture2D,
        .format = Format::RGBA8Unorm,
        .width = scr_width,
        .height = scr_height,
        .usage = TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING,
    });
    g_albedo_view = rendering_device->create_texture_view(g_albedo, TextureViewDesc{
                                                                        .dim = TextureViewDimension::Texture2D,
                                                                        .aspect = TextureAspect::Color,
                                                                    });

    // gbuffer sampler
    gbuffer_sampler = rendering_device->create_sampler(SamplerDesc{});
    // gbuffer bindgroup layout
    BindGroupLayoutDesc gbuffer_bg;
    gbuffer_bg.entries.emplace_back(BindGroupLayoutEntry{
        .binding = 0,
        .visibility = ShaderStage::FRAGMENT,
        .type = BindingType::Sampler,
    });
    for (uint32_t binding = 1; binding <= 4; binding++)
    {
        gbuffer_bg.entries.emplace_back(BindGroupLayoutEntry{
            .binding = binding,
            .visibility = ShaderStage::FRAGMENT,
            // 与 builtin-main/frag.glsl 对应：binding 0 是独立 sampler，1~4 是
            // `uniform texture2D`，因此这里是 SampledImage2D 而不是组合的 Texture2D。
            .type = BindingType::SampledImage2D,
        });
    }
    gbuffer_bg_layout = rendering_device->create_bind_group_layout(gbuffer_bg);
    if (!gbuffer_bg_layout.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create gbuffer_bg_layout\n");
        return false;
    }

    // gbuffer bindgroup

    BindGroupDesc gbuffer_bg_desc;
    gbuffer_bg_desc.label = "main-gbuffer";
    gbuffer_bg_desc.layout = gbuffer_bg_layout;
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 0,
        .resource = BindingResource{
            .type = BindingType::Sampler,
            .sampler = gbuffer_sampler,
        },
    });
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 1,
        .resource = BindingResource{
            .type = BindingType::SampledImage2D,
            .texture_view = g_position_view,
        }
    });
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 2,
        .resource = BindingResource{
            .type = BindingType::SampledImage2D,
            .texture_view = g_normal_view,
        }
    });
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 3,
        .resource = BindingResource{
            .type = BindingType::SampledImage2D,
            .texture_view = g_metallic_roughness_view,
        }
    });
    gbuffer_bg_desc.entries.emplace_back(BindGroupEntry{
        .binding = 4,
        .resource = BindingResource{
            .type = BindingType::SampledImage2D,
            .texture_view = g_albedo_view,
        }
    });
    gbuffer_bind_group = rendering_device->create_bind_group(gbuffer_bg_desc);
    if (!gbuffer_bind_group.is_valid())
    {
        std::printf("[ERROR] RenderingServer::init: failed to create gbuffer_bind_group\n");
        return false;
    }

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

    main_pass = memnew(RenderingMainPass);
    main_pass->init(context);

    gbuffer_pass = memnew(RenderingGBufferPass);
    gbuffer_pass->init(context);

    default_material = create_material_with_texture({});
    set_material_albedo(default_material, Color{200, 200, 200});
    set_material_metallic(default_material, 0.0);
    set_material_roughness(default_material, 0.5);
    
    return true;
}

void RenderingServer::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->queue_wait_idle();

    if (main_pass != nullptr)
    {
        main_pass->destroy();
        memdelete(main_pass);
    }

    if (gbuffer_pass != nullptr)
    {
        gbuffer_pass->destroy();
        memdelete(gbuffer_pass);
    }

    rendering_device->destroy_bind_group(gbuffer_bind_group);
    rendering_device->destroy_bind_group_layout(gbuffer_bg_layout);
    // 采样器最后销毁：gbuffer bind group 的 descriptor 持有它的非拥有指针。
    rendering_device->destroy_sampler(gbuffer_sampler);
    rendering_device->destroy_texture_view(g_position_view);
    rendering_device->destroy_texture_view(g_normal_view);
    rendering_device->destroy_texture_view(g_metallic_roughness_view);
    rendering_device->destroy_texture_view(g_albedo_view);
    rendering_device->destroy_texture(g_position);
    rendering_device->destroy_texture(g_normal);
    rendering_device->destroy_texture(g_metallic_roughness);
    rendering_device->destroy_texture(g_albedo);

    rendering_device->destroy_bind_group(frame_obj_bind_group);
    rendering_device->destroy_bind_group_layout(frame_objects_layout);
    rendering_device->destroy_bind_group_layout(material_layout);
    rendering_device->destroy_buffer(objects_uniform_buffer);
    rendering_device->destroy_buffer(frame_uniform_buffer);

    // TODO storage中的资源销毁
    for (const auto mesh : storage.meshes)
    {
        for (const auto &surface : mesh->surfaces)
        {
            rendering_device->destroy_buffer(surface.index_buffer);
            rendering_device->destroy_buffer(surface.vertex_buffer);
        }
    }
    storage.meshes.clear();
}

RID RenderingServer::create_scene()
{
    RID rid = storage.scenes.create(SceneData{.main_camera = 0});
    // TODO 暂时规定scene进入scene_tree后就成为current_scene
    current_scene = rid;
    return rid;
}

void RenderingServer::set_scene_env(RID scene, RID env)
{
    if (auto scene_data = storage.scenes.get_data(scene))
    {
        scene_data->env = env;
    }
}

void RenderingServer::set_scene_main_camera(RID scene, RID camera)
{
    if (auto scene_data = storage.scenes.get_data(scene))
    {
        scene_data->main_camera = camera;
    }
}

RID RenderingServer::create_environment()
{
    EnvironmentData data{
        .ambient_color = Color(128, 128, 128, 128),
        .ambient_strength = 1.0f,
    };
    return storage.environments.create(data);
}

void RenderingServer::set_environment_ambient_light(RID env, const Color &color, float strength)
{
    EnvironmentData *data = storage.environments.get_data(env);
    if (data != nullptr)
    {
        data->ambient_color = color;
        data->ambient_strength = strength;
    }
}

void RenderingServer::set_environment_skybox(RID env, RID skybox)
{
    if (auto env_data = storage.environments.get_data(env))
    {
        env_data->skybox = skybox;
    }
}

RID RenderingServer::create_skybox()
{
    // 每个天空盒复用 init() 中创建的默认立方体，只额外持有一张立方体贴图。
    return storage.skyboxes.create(SkyboxData{});
}

void RenderingServer::set_skybox_cubemap(RID skybox, uint32_t width, uint32_t height, uint8_t channels, const std::vector<uint8_t> &pixels, bool srgb, bool linear_filter)
{
}

RID RenderingServer::create_instance()
{
    InstanceData data;
    return storage.instances.create(data);
}

void RenderingServer::set_instance_mesh(RID instance, RID mesh)
{
    if (auto instance_data = storage.instances.get_data(instance))
    {
        instance_data->mesh = mesh;
    }
}

void RenderingServer::set_instance_transform(RID instance, const Transform3D &transform)
{
    if (auto instance_data = storage.instances.get_data(instance))
    {
        instance_data->transfrom = transform;
    }
}

void RenderingServer::set_instance_scene(RID instance, RID scene)
{
    if (auto instance_data = storage.instances.get_data(instance))
    {
        instance_data->scene = scene;
    }
}

void RenderingServer::set_instance_visible(RID instance, bool visible)
{
    if (auto instance_data = storage.instances.get_data(instance))
    {
        instance_data->visible = visible;
    }
}

void RenderingServer::set_instance_override_material(RID instance, RID material)
{
    if (auto instance_data = storage.instances.get_data(instance))
    {
        instance_data->override_material = material;
    }
}

RID RenderingServer::create_camera()
{
    CameraData data;
    return storage.cameras.create(data);
}

void RenderingServer::set_camera_transform(RID camera, const Transform3D &transform)
{
    if (auto camera_data = storage.cameras.get_data(camera))
    {
        camera_data->transform = transform;
    }
}

void RenderingServer::set_camera_perspective(RID camera, real_t fovy, real_t aspect, real_t near, real_t far)
{
    if (auto camera_data = storage.cameras.get_data(camera))
    {
        camera_data->projection = Projection::create_perspective(fovy, aspect, near, far);
    }
}

void RenderingServer::set_camera_orthogonal(RID camera, real_t left, real_t right, real_t bottom, real_t top, real_t near, real_t far)
{
    if (auto camera_data = storage.cameras.get_data(camera))
    {
        camera_data->projection = Projection::create_orthogonal(left, right, bottom, top, near, far);
    }
}

void RenderingServer::free(RID rid)
{
    switch (RIDUtil::get_type(rid))
    {
    case RIDType::Camera:
        storage.cameras.free(rid);
        break;
    case RIDType::Mesh:
        storage.meshes.free(rid);
        break;
    case RIDType::Instance:
        storage.instances.free(rid);
        break;
    case RIDType::Texture:
        storage.textures.free(rid);
        break;
    case RIDType::Material:
        storage.materials.free(rid);
        break;
    case RIDType::Scene:
        if (current_scene == rid)
            current_scene = 0;
        storage.scenes.free(rid);
        break;
    case RIDType::Environment:
        storage.environments.free(rid);
        break;
    case RIDType::Skybox:
        storage.skyboxes.free(rid);
        break;
    case RIDType::Shader:
        storage.shaders.free(rid);
        break;
    case RIDType::Light:
        storage.lights.free(rid);
        break;
    default:
        break;
    }
}

void RenderingServer::sync()
{
}

void RenderingServer::draw()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();

    // 数据准备 ---------------------------------------------------------------------------------

    SceneData *scene_data = storage.scenes.get_data(current_scene);
    if (scene_data == nullptr)
    {
        std::printf("[WARN] draw: current scene is missing\n");
        return;
    }
    CameraData *camera_data = storage.cameras.get_data(scene_data->main_camera);
    if (camera_data == nullptr)
    {
        std::printf("[WARN] draw: main camera is missing\n");
        return;
    }
    EnvironmentData *env_data = storage.environments.get_data(scene_data->env);
    if (env_data == nullptr)
    {
        std::printf("[WARN] draw: environment is missing\n");
        return;
    }
    // auto skybox_data = storage.skyboxes.get_data(env_data->skybox);

    // 相机变换
    real_t view[16];
    camera_data->transform.affine_inverse().get_mat4(view);
    real_t *projection = camera_data->projection.data;

    draw_items.clear();

    // 过滤出可渲染的实例
    for (InstanceData *instance : storage.instances)
    {
        if (!instance->visible)
            continue;
        MeshData *mesh_data = storage.meshes.get_data(instance->mesh);
        if (mesh_data == nullptr)
        {
            std::printf("[WARN] drawing instance with empty mesh data\n");
            continue;
        }

        for (const Surface &surface : mesh_data->surfaces)
        {
            // TODO 暂时不实现材质
            MaterialData *material_data = storage.materials.get_data(surface.material);
            // 没有绑定材质，用回退材质或默认材质
            if (material_data == nullptr)
            {
                material_data = storage.materials.get_data(instance->override_material == 0 ? default_material : instance->override_material);
            }
            if (material_data == nullptr)
            {
                std::printf("[WARN] drawing surface without a valid material\n");
                continue;
            }
            DrawItem item;
            item.surface = surface.surface;
            item.material = material_data;
            item.transform = instance->transfrom;
            item.index_count = surface.index_count;
            item.vertex_buffer = surface.vertex_buffer;
            item.index_buffer = surface.index_buffer;
            draw_items.push_back(item);
        }
    }

    // 写入frame uniform buffer
    FrameUniforms frame_uniforms{};
    // view变换
    memcpy(frame_uniforms.view, view, sizeof(view));
    // projection变换
    memcpy(frame_uniforms.projection, projection, 16 * sizeof(real_t));
    // 相机世界坐标
    frame_uniforms.camera_position[0] = camera_data->transform.origin.x;
    frame_uniforms.camera_position[1] = camera_data->transform.origin.y;
    frame_uniforms.camera_position[2] = camera_data->transform.origin.z;
    frame_uniforms.camera_position[3] = 1;
    // 屏幕大小
    uint32_t swp_w, swp_h;
    rendering_device->get_swapchain_size(swp_w, swp_h);
    frame_uniforms.screen_size[0] = swp_w;
    frame_uniforms.screen_size[1] = swp_h;
    // TODO 环境光颜色和强度
    // TODO 灯光uniforms

    // 写入frame uniform buffer
    rendering_device->queue_write_buffer(frame_uniform_buffer, 0, &frame_uniforms, sizeof(FrameUniforms));

    // 写入object uniform buffer。每个物体按 object_uniform_stride 排列，后面的
    // 动态偏移与之一一对应（不能按 sizeof(ObjectUniforms) 紧密排列，偏移可能不满足
    // minUniformBufferOffsetAlignment）。
    // 写入object uniform buffer
    if (!draw_items.empty())
    {
        if (draw_items.size() > max_object_count)
        {
            std::printf("[WARN] RenderingServer::draw: %zu draw items exceed object uniform capacity %u, "
                        "extra items are skipped\n",
                        draw_items.size(), max_object_count);
            draw_items.resize(max_object_count);
        }
        std::vector<uint8_t> object_buffer(
            static_cast<size_t>(object_uniform_stride) * draw_items.size(), 0);
        uint32_t index = 0;
        for (const auto &item : draw_items)
        {
            real_t obj_transform[16];
            item.transform.get_mat4(obj_transform);
            auto uniforms = reinterpret_cast<ObjectUniforms *>(object_buffer.data() + static_cast<size_t>(object_uniform_stride) * index);
            memcpy(uniforms->model, obj_transform, sizeof(obj_transform));
        }
        rendering_device->queue_write_buffer(objects_uniform_buffer, 0, object_buffer.data(),
                                             object_buffer.size());
    }

    encoder = rendering_device->create_command_encoder();

    RenderPassContext context{
        .encoder = encoder,
        .frame_uniform_buffer = frame_uniform_buffer,
        .objects_uniform_buffer = objects_uniform_buffer,
        .frame_obj_bind_group = frame_obj_bind_group,
        .frame_objects_layout = frame_objects_layout,
        .material_layout = material_layout,
        .gbuffer_bind_group = gbuffer_bind_group,
        .gbuffer_bg_layout = gbuffer_bg_layout,
        .g_position = g_position_view,
        .g_normal = g_normal_view,
        .g_metallic_roughness = g_metallic_roughness_view,
        .g_albedo = g_albedo_view,
    };
    gbuffer_pass->process(context, draw_items, nullptr);
    main_pass->process(context, draw_items, nullptr);

    const auto command_buffer = rendering_device->encoder_finish(encoder);
    rendering_device->queue_submit(command_buffer);
    rendering_device->present();

    // 一帧渲染完成，销毁命令缓冲
    rendering_device->queue_wait_idle();
    rendering_device->destroy_command_buffer(command_buffer);
}