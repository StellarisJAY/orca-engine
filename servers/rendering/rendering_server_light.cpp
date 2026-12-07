#include "rendering_server.h"
#include "shader_loader.h"
#include "rendering_pass.h"
#include "rendering_uniforms.h"

RID RenderingServer::create_light()
{
    uint32_t index = 0;
    // 分配idx
    for(uint32_t index = 0; index < light_uniform_indices.size(); index++)
    {
        if(light_uniform_indices[index] == false)
        {
            light_uniform_indices[index] = true;
            break;
        }
    }

    if(index == light_uniform_indices.size()) 
    {
        throw std::runtime_error("can't create light, reached light count limit");
    }

    lights_buffer_dirty = true;

    return storage.lights.create(LightData{
        .transform = Transform3D(),
        .uniform_idx = index,
        .final_color = Color(255, 255, 255),
        .type = 0,
        .intensity = 1.0f,
    });
}

void RenderingServer::set_light_transform(RID light, const Transform3D &transform)
{
    if (auto light_data = storage.lights.get_data(light))
    { 
        lights_buffer_dirty = true;
        light_data->transform = transform;
    }
}

void RenderingServer::set_light_color(RID light, const Color &color)
{
    LightData *light_data = storage.lights.get_data(light);
    if (light_data)
    {
        lights_buffer_dirty = true;
        // TODO 温度和颜色计算最终颜色
        light_data->final_color = color;
        light_data->base_color = color;
    }
}

void RenderingServer::set_light_type(RID light, uint32_t type)
{
    if (auto light_data = storage.lights.get_data(light))
    {
        lights_buffer_dirty = true;
        light_data->type = type;
    }
}

void RenderingServer::set_light_scene(RID light, RID scene)
{
    SceneData *scene_data = storage.scenes.get_data(scene);
    if (scene_data)
    {
        for (auto l : scene_data->lights)
        {
            if (l == light)
                return;
        }
        scene_data->lights.push_back(light);
    }
}

void RenderingServer::set_light_cast_shadow(RID light, bool shadow)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    auto light_data = storage.lights.get_data(light);
    if (light_data == nullptr)
        return;
    if (light_data->cast_shadow && shadow)
        return;
    // 关闭阴影，销毁灯光深度图
    if (light_data->cast_shadow && !shadow)
    {
        if (light_data->depth_map_view.is_valid())
            rendering_device->destroy_texture_view(light_data->depth_map_view);
        if (light_data->depth_map.is_valid())
            rendering_device->destroy_texture(light_data->depth_map);
        return;
    }
    // 开启阴影，创建灯光深度图
    if (shadow)
    {
        const auto depth_map = rendering_device->create_texture(TextureDescRefactor{
            .dim = TextureDimension::Texture2D, // TODO 点光源的立方体贴图
            .format = Format::Depth32Float,
            .width = DEPTH_MAP_W,
            .height = DEPTH_MAP_H,
            .usage = TextureUsage::RENDER_ATTACHMENT,
        });
        const auto depth_map_view = rendering_device->create_texture_view(depth_map, TextureViewDesc{
                                                                                         .dim = TextureViewDimension::Texture2D,
                                                                                         .aspect = TextureAspect::DepthOnly,
                                                                                     });
        light_data->depth_map = depth_map;
        light_data->depth_map_view = depth_map_view;
    }
}

void RenderingServer::set_light_temperature(RID light, float temperature)
{
    LightData *light_data = storage.lights.get_data(light);
    if (light_data)
    {
        lights_buffer_dirty = true;
        // TODO 温度和颜色计算最终颜色
        light_data->temperature = temperature;
    }
}

void RenderingServer::set_light_direction(RID light, const Vector3 &direction)
{
    if (auto light_data = storage.lights.get_data(light))
    {
        lights_buffer_dirty = true;
        light_data->direction = direction;
        light_data->light_space_transform = Transform3D::look_at(direction * light_data->shadow_distance * -1, direction, Vector3::UP);
    }
}

void RenderingServer::set_light_intensity(RID light, float intensity)
{
    if (auto light_data = storage.lights.get_data(light))
    {
        lights_buffer_dirty = true;
        light_data->intensity = std::max(0.0f, intensity);
    }
}
