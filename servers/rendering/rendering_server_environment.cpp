#include "rendering_server.h"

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
    // TODO 加载默认立方体
    return storage.skyboxes.create(SkyboxData{});
}

namespace
{
    Format get_cubemap_texture_format(uint8_t channels, bool srgb)
    {
        if (srgb)
            return Format::RGBA8UnormSrgb;
        else if (channels == 4 || channels == 3)
            return Format::RGBA8Unorm;
        else if (channels == 1)
            return Format::R8Unorm;
        else if (channels == 2)
            return Format::RG8Unorm;
        else
        {
            throw std::invalid_argument("unknown texture format");
        }
    }
}

void RenderingServer::set_skybox_cubemap(RID skybox, uint32_t width, uint32_t height, uint8_t channels, const std::vector<uint8_t> &pixels, bool srgb, bool linear_filter)
{
    // TODO 天空盒立方体贴图
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    auto skybox_data = storage.skyboxes.get_data(skybox);
    if (skybox_data == nullptr)
    {
        throw std::invalid_argument("invalid skybox RID");
    }
    // 
    TextureDescRefactor cubemap_desc;
    cubemap_desc.label = "skybox_cubemap_texture";
    cubemap_desc.dim = TextureDimension::Cube;
    cubemap_desc.format = get_cubemap_texture_format(channels, srgb);
    cubemap_desc.width = width;
    cubemap_desc.height = height;
    cubemap_desc.mip_levels = 1;
    cubemap_desc.usage = TextureUsage::TEXTURE_BINDING | TextureUsage::COPY_DST;
    skybox_data->cubemap_texture = rendering_device->create_texture(cubemap_desc);

    // 六层纹理
}