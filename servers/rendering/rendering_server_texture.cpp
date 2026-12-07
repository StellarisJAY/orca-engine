#include "rendering_server.h"

namespace
{
    Format get_texture_format(uint8_t channels, bool srgb)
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

    /// @brief 尺寸允许的最大 mip 层数（含第 0 层）。
    uint32_t max_mip_levels(uint32_t width, uint32_t height)
    {
        uint32_t size = width > height ? width : height;
        uint32_t levels = 1;
        while (size > 1)
        {
            size >>= 1;
            ++levels;
        }
        return levels;
    }

    TextureData create_texture_internal(uint32_t width, uint32_t height, uint8_t channels, bool srgb, TextureDimension dim, bool mipmap = false)
    {
        if (width == 0 || height == 0 || channels == 0 || channels > 4)
        {
            std::printf("[ERROR] set_texture_image: invalid texture size %ux%u, channels=%u\n",
                        width, height, static_cast<unsigned>(channels));
            throw std::invalid_argument("invalid texture size");
        }

        auto rendering_device = RenderingDeviceRefactor::get_singleton();

        TextureDescRefactor desc;
        desc.dim = dim;
        desc.width = width;
        desc.height = height;
        desc.usage = TextureUsage::TEXTURE_BINDING | TextureUsage::COPY_DST | TextureUsage::COPY_SRC;
        desc.samples_count = 1;
        desc.format = get_texture_format(channels, srgb);
        if (mipmap)
            desc.mip_levels = max_mip_levels(width, height); // 可选mipmap

        TextureData texture_data;
        texture_data.handle = rendering_device->create_texture(desc);
        texture_data.mipmap = mipmap;
        texture_data.width = width;
        texture_data.height = height;
        texture_data.channels = channels;
        texture_data.layers = dim == TextureDimension::Cube ? 6 : 1;
        texture_data.format = desc.format;
        texture_data.srgb = srgb;
        return texture_data;
    }
};

RID RenderingServer::create_texture()
{
    return storage.textures.create(TextureData());
}

void RenderingServer::set_texture_image(
    RID texture,
    uint32_t width,
    uint32_t height,
    uint8_t channels,
    const std::vector<uint8_t> &pixels,
    bool srgb,
    bool repeat,
    bool linear_filter,
    bool gen_mipmap)
{
}

RID RenderingServer::create_texture_2d(uint32_t width, uint32_t height, uint8_t channels, bool srgb, bool mipmap)
{
    return storage.textures.create(create_texture_internal(width, height, channels, srgb, TextureDimension::Texture2D, mipmap));
}

RID RenderingServer::create_texture_3d(uint32_t width, uint32_t height, uint8_t channels, bool srgb, bool mipmap)
{

    return storage.textures.create(create_texture_internal(width, height, channels, srgb, TextureDimension::Cube, mipmap));
}

void RenderingServer::set_texture_sampler(RID texture, bool repeat, bool linear_filter)
{
    const auto texture_data = storage.textures.get_data(texture);
    if (texture_data == nullptr)
    {
        throw std::invalid_argument("invalid texture RID");
    }
    SamplerDesc desc;
    desc.address_u = repeat ? AddressMode::Repeat : AddressMode::ClampToEdge;
    desc.address_v = repeat ? AddressMode::Repeat : AddressMode::ClampToEdge;
    desc.address_w = repeat ? AddressMode::Repeat : AddressMode::ClampToEdge;
    desc.mag_filter = linear_filter ? FilterMode::Linear : FilterMode::Nearest;
    desc.min_filter = linear_filter ? FilterMode::Linear : FilterMode::Nearest;
    desc.mipmap_filter = linear_filter ? FilterMode::Linear : FilterMode::Nearest;

    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    texture_data->sampler = rendering_device->create_sampler(desc);
    texture_data->linear_filter = linear_filter;
    texture_data->repeat = repeat;
}

void RenderingServer::write_texture(RID texture, uint8_t layer, uint32_t x, uint32_t y, uint32_t width, uint32_t height, const std::vector<uint8_t> &pixels)
{
    const auto texture_data = storage.textures.get_data(texture);
    if (texture_data == nullptr)
    {
        throw std::invalid_argument("invalid texture RID");
    }

    const size_t expected_bytes = static_cast<size_t>(width) * static_cast<size_t>(height) * static_cast<size_t>(texture_data->channels);
    if (pixels.size() < expected_bytes)
    {
        throw std::invalid_argument("invalid pixel buffer, mismatch size");
    }

    if (x + width > texture_data->width || y + height > texture_data->height)
    {
        throw std::invalid_argument("invalid origin x,y");
    }

    if (layer >= texture_data->layers)
    {
        throw std::invalid_argument("invalid texture layer");
    }

    if (!texture_data->handle.is_valid())
    {
        throw std::invalid_argument("invalid texture rid, handle is invalid");
    }

    auto rendering_device = RenderingDeviceRefactor::get_singleton();

    TextureWriteDesc desc;
    desc.array_layer = layer;
    desc.bytes_per_row = 0;
    desc.width = width;
    desc.height = height;
    desc.origin_x = x;
    desc.origin_y = y;
    desc.data_size = pixels.size();
    desc.data = pixels.data();

    // 三通道转四通道
    std::vector<uint8_t> expand_pixels;
    if (texture_data->channels == 3)
    {
        const size_t pixel_count = static_cast<size_t>(width) * static_cast<size_t>(height);
        expand_pixels.resize(pixel_count * 4);
        for (size_t i = 0; i < pixel_count; ++i)
        {
            const size_t off0 = i * 3;
            const size_t off1 = i * 4;
            expand_pixels[off1] = pixels[off0];
            expand_pixels[off1 + 1] = pixels[off0 + 1];
            expand_pixels[off1 + 2] = pixels[off0 + 2];
            expand_pixels[off1 + 3] = 255;
        }
        desc.data_size = expand_pixels.size();
        desc.data = expand_pixels.data();
    }

    rendering_device->queue_write_texture(texture_data->handle, desc);
}

void RenderingServer::generate_texture_mipmap(RID texture)
{
    const auto texture_data = storage.textures.get_data(texture);
    if (texture_data == nullptr)
    {
        throw std::invalid_argument("invalid texture RID");
    }
    if (!texture_data->mipmap || !texture_data->handle.is_valid())
        return;

    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->generate_mip_map(texture_data->handle);
}

void RenderingServer::free_texture(RID texture)
{
    auto texture_data = storage.textures.get_data(texture);
    if (texture_data == nullptr)
        return;
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->destroy_sampler(texture_data->sampler);
    rendering_device->destroy_texture(texture_data->handle);
    storage.textures.free(texture);
}
