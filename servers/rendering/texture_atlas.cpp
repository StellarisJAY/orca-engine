#include "texture_atlas.h"

#include <cstddef>
#include <memory>
#include <stdexcept>

#include "rhi_validation.h"

void TextureAtlas::init(const TextureAtlasDesc &desc)
{
    if (is_initialized())
    {
        throw std::runtime_error("duplicate initialization of texture atlas");
    }
    if (desc.width == 0 || desc.height == 0)
    {
        throw std::invalid_argument("invalid atlas width or height");
    }
    if (desc.entry_width == 0 || desc.entry_height == 0 ||
        desc.entry_width > desc.width || desc.entry_height > desc.height)
    {
        throw std::invalid_argument("invalid atlas entry size");
    }
    if (desc.format == Format::Undefined || rhi_format_texel_size(desc.format) == 0)
    {
        throw std::invalid_argument("invalid atlas format");
    }

    auto rendering_device = RenderingDeviceRefactor::get_singleton();

    TextureDescRefactor texture_desc;
    texture_desc.dim = TextureDimension::Texture2D;
    texture_desc.width = desc.width;
    texture_desc.height = desc.height;
    texture_desc.label = "texture-atlas";
    texture_desc.mip_levels = 1; // 不开启mipmap避免纹理混合
    texture_desc.usage = TextureUsage::COPY_SRC | TextureUsage::COPY_DST |
                         TextureUsage::RENDER_ATTACHMENT | TextureUsage::TEXTURE_BINDING;
    texture_desc.format = desc.format;
    const TextureHandle new_atlas = rendering_device->create_texture(texture_desc);
    if (!new_atlas.is_valid())
    {
        throw std::runtime_error("failed to create texture atlas texture");
    }

    // 整个 atlas 共用一个 2D 视图：子纹理只通过 UV 偏移采样，不需要单独的视图。
    TextureViewDesc view_desc;
    view_desc.dim = TextureViewDimension::Texture2D;
    view_desc.aspect = rhi_format_is_depth(desc.format) ? TextureAspect::DepthOnly : TextureAspect::Color;
    const TextureViewHandle new_atlas_view = rendering_device->create_texture_view(new_atlas, view_desc);
    if (!new_atlas_view.is_valid())
    {
        rendering_device->destroy_texture(new_atlas);
        throw std::runtime_error("failed to create texture atlas view");
    }

    atlas = new_atlas;
    atlas_view = new_atlas_view;

    width = desc.width;
    height = desc.height;
    entry_height = desc.entry_height;
    entry_width = desc.entry_width;
    columns = width / entry_width;
    rows = height / entry_height;
    format = desc.format;

    const uint32_t size = columns * rows;
    alloced.assign(size, false);
    entries.resize(size);
    for (uint32_t index = 0; index < size; index++)
    {
        entries[index] = TextureAtlasEntry(index, entry_width, entry_height);
    }

    // create_texture 之后内容未定义；按接口约定把整张 atlas 清 0。
    const uint64_t zero_bytes = static_cast<uint64_t>(width) * static_cast<uint64_t>(height) *
                                rhi_format_texel_size(format);
    const std::vector<uint8_t> zero_pixels(static_cast<size_t>(zero_bytes), 0);
    TextureWriteDesc clear_desc;
    clear_desc.origin_x = 0;
    clear_desc.origin_y = 0;
    clear_desc.width = width;
    clear_desc.height = height;
    clear_desc.bytes_per_row = 0;
    clear_desc.data = zero_pixels.data();
    clear_desc.data_size = zero_pixels.size();
    rendering_device->queue_write_texture(atlas, clear_desc);
}

void TextureAtlas::destroy()
{
    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    if (rendering_device)
    {
        // 视图持有父纹理的非拥有指针，必须先销毁视图。
        if (atlas_view.is_valid())
        {
            rendering_device->destroy_texture_view(atlas_view);
        }
        if (atlas.is_valid())
        {
            rendering_device->destroy_texture(atlas);
        }
    }

    atlas_view = {};
    atlas = {};
    entries.clear();
    alloced.clear();
    width = 0;
    height = 0;
    entry_width = 0;
    entry_height = 0;
    columns = 0;
    rows = 0;
    format = Format::Undefined;
}

TextureAtlasEntry TextureAtlas::alloc()
{
    if (!is_initialized())
    {
        throw std::runtime_error("texture atlas is not initialized");
    }

    uint32_t index = 0;
    for (; index < alloced.size(); index++)
    {
        if (alloced[index] == false)
        {
            break;
        }
    }
    if (index == alloced.size())
    {
        throw std::runtime_error("can't alloc texture entry, atlas full");
    }
    TextureAtlasEntry entry(index, entry_width, entry_height);
    entries[index] = entry;
    alloced[index] = true;
    return entry;
}

void TextureAtlas::write(const TextureAtlasEntry &entry, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                         const std::vector<uint8_t> &pixels) const
{
    validate_entry(entry);

    if (w == 0 || h == 0)
    {
        throw std::invalid_argument("invalid atlas write region");
    }
    // 先做加法前的上界检查，避免 x + w 这种 uint32 溢出。
    if (x > entry_width || y > entry_height || w > entry_width - x || h > entry_height - y)
    {
        throw std::invalid_argument("atlas write region exceeds the entry");
    }

    const uint32_t texel_size = rhi_format_texel_size(format);
    const uint64_t required_bytes = static_cast<uint64_t>(w) * static_cast<uint64_t>(h) * texel_size;
    if (pixels.size() < required_bytes)
    {
        throw std::invalid_argument("pixel buffer is smaller than the atlas write region");
    }

    const uint32_t index = entry.get_index();
    const uint32_t origin_x = (index % columns) * entry_width + x;
    const uint32_t origin_y = (index / columns) * entry_height + y;

    TextureWriteDesc write_desc;
    write_desc.mip_level = 0;
    write_desc.array_layer = 0;
    write_desc.origin_x = origin_x;
    write_desc.origin_y = origin_y;
    write_desc.width = w;
    write_desc.height = h;
    // 输入按行紧密打包；子纹理的像素行之间没有额外的 atlas 行距。
    write_desc.bytes_per_row = 0;
    write_desc.data = pixels.data();
    write_desc.data_size = pixels.size();

    auto rendering_device = RenderingDeviceRefactor::get_singleton();
    rendering_device->queue_write_texture(atlas, write_desc);
}

void TextureAtlas::dealloc(TextureAtlasEntry entry)
{
    validate_entry(entry);

    // 清空残留纹理数据：槽位会被重新分配，旧内容不能泄漏给下一张子纹理。
    // queue_write_texture 是同步上传，返回时清空已经完成。
    const uint32_t texel_size = rhi_format_texel_size(format);
    const uint64_t clear_bytes = static_cast<uint64_t>(entry_width) * static_cast<uint64_t>(entry_height) *
                                 texel_size;
    const std::vector<uint8_t> zero_pixels(static_cast<size_t>(clear_bytes), 0);
    write(entry, 0, 0, entry_width, entry_height, zero_pixels);

    const uint32_t index = entry.get_index();
    alloced[index] = false;
    entries[index] = TextureAtlasEntry(index, entry_width, entry_height);
}

bool TextureAtlas::get_entry_origin(const TextureAtlasEntry &entry, uint32_t &out_x, uint32_t &out_y) const
{
    if (!is_initialized() || columns == 0 || entry.get_index() >= entries.size() ||
        entry.get_width() != entry_width || entry.get_height() != entry_height)
    {
        return false;
    }

    out_x = (entry.get_index() % columns) * entry_width;
    out_y = (entry.get_index() / columns) * entry_height;
    return true;
}

void TextureAtlas::validate_entry(const TextureAtlasEntry &entry) const
{
    if (!is_initialized())
    {
        throw std::runtime_error("texture atlas is not initialized");
    }
    if (entry.get_index() >= entries.size())
    {
        throw std::invalid_argument("invalid atlas entry index");
    }
    if (entry.get_width() != entry_width || entry.get_height() != entry_height)
    {
        throw std::invalid_argument("atlas entry does not belong to this atlas");
    }
    if (!alloced[entry.get_index()])
    {
        throw std::invalid_argument("atlas entry is not allocated");
    }
}
