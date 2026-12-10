#include "rendering_server.h"
#include "shader_loader.h"
#include "rendering_pass.h"
#include "rendering_uniforms.h"
#include <tuple>

namespace
{
    /// @brief distance, Kc, Kd, Kq
    static constexpr std::tuple<real_t, real_t, real_t, real_t> distance_attenuation[] = {
        {7, 1.0, 0.7, 1.8},
        {13, 1.0, 0.35, 0.44},
        {20, 1.0, 0.22, 0.20},
        {32, 1.0, 0.14, 0.07},
        {50, 1.0, 0.09, 0.032},
        {65, 1.0, 0.07, 0.017},
        {100, 1.0, 0.045, 0.0075},
        {160, 1.0, 0.027, 0.0028},
        {200, 1.0, 0.022, 0.0019},
        {325, 1.0, 0.014, 0.0007},
        {600, 1.0, 0.007, 0.0002},
        {3250, 1.0, 0.0014, 0.000007},
    };

    std::tuple<real_t, real_t, real_t> get_distance_attenuation(real_t distance)
    {
        for (const auto &group : distance_attenuation)
        {
            real_t d = std::get<0>(group), kc = std::get<1>(group), kl = std::get<2>(group), kq = std::get<3>(group);
            if (distance >= d)
            {
                return {kc, kl, kq};
            }
        }
        return {1.0, 0.0014, 0.000007};
    }
}

RID RenderingServer::create_light()
{
    uint32_t index = 0;
    // 分配idx
    for (; index < light_uniform_indices.size(); index++)
    {
        if (light_uniform_indices[index] == false)
        {
            light_uniform_indices[index] = true;
            break;
        }
    }

    if (index == light_uniform_indices.size())
    {
        throw std::runtime_error("can't create light, reached light count limit");
    }

    lights_buffer_dirty = true;
    return storage.lights.create(LightData{
        .uniform_idx = index,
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
        lights_buffer_dirty = true;
    }
}

void RenderingServer::set_light_cast_shadow(RID light, bool shadow)
{
    auto light_data = storage.lights.get_data(light);
    if (light_data == nullptr)
        return;
    if (light_data->cast_shadow == shadow)
        return;
    if (shadow)
    {
        // 开启阴影，创建灯光深度图
        light_data->depthmap_entry = lights_depth_atlas.alloc();
        light_data->cast_shadow = true;
        const real_t range = light_data->shadow_range;
        const real_t distance = light_data->shadow_distance;
        light_data->light_space_projection = Projection::create_orthogonal(-range, range,
                                                                           -range, range,
                                                                           distance - range, distance + range,
                                                                           true);
        // Projection::create_orthogonal 生成的是 OpenGL 的 NDC z ∈ [-1, 1]，而 Vulkan 的
        // clip/depth 范围是 [0, 1] 且会在 z < 0 处裁剪。
        light_data->light_space_projection.columns[2].z *= 0.5;
        light_data->light_space_projection.columns[3].z =
            light_data->light_space_projection.columns[3].z * 0.5 + 0.5;
    }
    else
    {
        // 关闭阴影，释放灯光深度图
        lights_depth_atlas.dealloc(light_data->depthmap_entry);
        light_data->depthmap_entry = TextureAtlasEntry();
        light_data->cast_shadow = false;
    }
    // 阴影矩阵需要重新写入 shadow uniform buffer
    lights_buffer_dirty = true;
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
        const Vector3 light_direction = direction.normalized();
        light_data->light_space_transform =
            Transform3D::look_at(light_direction * -light_data->shadow_distance, light_direction, Vector3::UP);
    }
}

void RenderingServer::set_light_distance(RID light, float distance)
{
    if (auto light_data = storage.lights.get_data(light))
    {
        lights_buffer_dirty = true;
        light_data->distance = distance;
        const auto k = get_distance_attenuation(distance);
        light_data->kc = std::get<0>(k);
        light_data->kl = std::get<1>(k);
        light_data->kq = std::get<2>(k);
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

void RenderingServer::free_light(RID light)
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    auto light_data = storage.lights.get_data(light);
    if (light_data == nullptr)
        return;
}
