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

    // 销毁灯光uniform buffer
    rendering_device->destroy_buffer(lights_buffer);

    // TODO storage中的资源销毁
    // 销毁顶点缓冲
    for (const auto mesh : storage.meshes)
    {
        for (const auto &surface : mesh->surfaces)
        {
            rendering_device->destroy_buffer(surface.index_buffer);
            rendering_device->destroy_buffer(surface.vertex_buffer);
        }
    }
    storage.meshes.clear();

    // 销毁灯光
    storage.lights.for_each([this](RID rid, const LightData &data)
                            { this->free_light(rid); });
    storage.lights.clear();

    // 销毁阴影图集
    lights_depth_atlas.destroy();

    // 销毁材质
    storage.materials.for_each([this](RID rid, const MaterialData &data)
                               { this->free_material(rid); });
    storage.materials.clear();

    // 销毁纹理
    storage.textures.for_each([this](RID rid, const TextureData &data)
                              { this->free_texture(rid); });
    storage.textures.clear();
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

void sync_lights_buffer(const RenderingStorage &storage, const SceneData *const scene_data, const GPUBufferHandle &lights_buffer)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    // 写入灯光uniforms
    LightUniforms lights;
    for (const RID &rid : scene_data->lights)
    {
        const auto light = storage.lights.get_data(rid);
        if (light == nullptr)
            continue;
        uint32_t idx = light->uniform_idx;
        const uint32_t offset = idx * 4;
        lights.light_position[offset + 0] = light->transform.origin.x;
        lights.light_position[offset + 1] = light->transform.origin.y;
        lights.light_position[offset + 2] = light->transform.origin.z;
        lights.light_position[offset + 3] = 1.0;

        real_t light_color[3];
        light->final_color.normalize_rgb(light_color);
        lights.light_color_intensity[offset + 0] = light_color[0];
        lights.light_color_intensity[offset + 1] = light_color[1];
        lights.light_color_intensity[offset + 2] = light_color[2];
        lights.light_color_intensity[offset + 3] = light->intensity;

        lights.light_direction_distance[offset + 0] = light->direction.x;
        lights.light_direction_distance[offset + 1] = light->direction.y;
        lights.light_direction_distance[offset + 2] = light->direction.z;
        lights.light_direction_distance[offset + 3] = light->distance;

        lights.flags[offset + 0] = 1;
        lights.flags[offset + 1] = light->type;
        lights.flags[offset + 2] = light->cast_shadow ? 1 : 0;
        lights.flags[offset + 3] = light->depthmap_entry.get_index();

        lights.lights_args[offset + 0] = light->kc;
        lights.lights_args[offset + 1] = light->kl;
        lights.lights_args[offset + 2] = light->kq;

        real_t mat[16];
        light->light_space_transform.get_mat4(mat);
        memcpy(lights.lights_view + idx * 16, mat, 16);
        auto projection = light->light_space_projection.data;
        memcpy(lights.lights_projection + idx * 16, light->light_space_projection.data, 16);
    }
    rendering_device->queue_write_buffer(lights_buffer, 0, &lights, sizeof(LightUniforms));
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
    // 环境光颜色和强度
    real_t ambient_color[3];
    env_data->ambient_color.normalize_rgb(ambient_color);
    memcpy(frame_uniforms.ambient_color_strength, ambient_color, sizeof(ambient_color));
    frame_uniforms.ambient_color_strength[3] = env_data->ambient_strength;
    // 写入frame uniform buffer
    rendering_device->queue_write_buffer(frame_uniform_buffer, 0, &frame_uniforms, sizeof(FrameUniforms));

    if (lights_buffer_dirty)
    {
        sync_lights_buffer(storage, scene_data, lights_buffer);
        lights_buffer_dirty = false;
    }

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
        .lights_buffer = lights_buffer,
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