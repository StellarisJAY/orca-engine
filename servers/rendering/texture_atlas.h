#pragma once

#include "rendering_device_refactor.h"
#include "rendering_uniforms.h"

/// @brief 纹理集里的一张子纹理。
///
/// entry 只记录"逻辑位置"：子纹理在 atlas 网格中的槽位下标（index）与尺寸
class TextureAtlasEntry
{
public:
    TextureAtlasEntry() = default;
    TextureAtlasEntry(uint32_t index, uint32_t w, uint32_t h) : index(index), width(w), height(h) {}
    uint32_t get_width() const { return width; }
    uint32_t get_height() const { return height; }
    uint32_t get_index() const { return index; }

    bool operator==(const TextureAtlasEntry &other) const
    {
        return index == other.index && width == other.width && height == other.height;
    }
    bool operator!=(const TextureAtlasEntry &other) const { return !(*this == other); }

private:
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t index = 0;
};

struct TextureAtlasDesc
{
    /// @brief 纹理集宽度
    uint32_t width = 0;
    /// @brief 纹理集高度
    uint32_t height = 0;
    /// @brief 子纹理宽度
    uint32_t entry_width = 0;
    /// @brief 子纹理高度
    uint32_t entry_height = 0;
    /// @brief 纹理格式（所有子纹理共用；阴影图使用 Depth32Float）
    Format format = Format::RGBA8UnormSrgb;
};

/// @brief 纹理集合，用一张大纹理保存多张同尺寸、同格式的子纹理。
/// 生命周期：init → alloc/write/dealloc → destroy。destroy 后 atlas_view 与所有
/// 已分配的 entry 全部失效。
class TextureAtlas
{
public:
    TextureAtlas() = default;
    TextureAtlas(const TextureAtlas &) = delete;
    TextureAtlas &operator=(const TextureAtlas &) = delete;

    /// @brief 初始化纹理集，会创建 GPU 侧纹理并填充0
    /// @param desc
    void init(const TextureAtlasDesc &desc);
    /// @brief 销毁纹理集，所有子纹理view会失效
    void destroy();
    /// @brief 分配一张子纹理
    /// @return entry
    TextureAtlasEntry alloc();
    /// @brief 在entry的子纹理写入
    /// @param entry
    /// @param x 子纹理内部偏移x
    /// @param y 子纹理内部偏移y
    /// @param w 写入宽度
    /// @param h 写入高度
    /// @param pixels 紧密打包的像素数据，至少 w*h*每像素字节数 字节
    void write(const TextureAtlasEntry &entry, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const std::vector<uint8_t> &pixels) const;
    /// @brief 释放子纹理
    /// @param entry
    void dealloc(TextureAtlasEntry entry);

    bool is_initialized() const { return atlas.is_valid(); }
    /// @brief 整张 atlas 纹理，用于采样/渲染目标
    TextureHandle get_texture() const { return atlas; }
    /// @brief 覆盖整张 atlas 的 2D 视图（深度格式自动使用 DepthOnly aspect）
    TextureViewHandle get_texture_view() const { return atlas_view; }
    uint32_t get_width() const { return width; }
    uint32_t get_height() const { return height; }
    uint32_t get_entry_width() const { return entry_width; }
    uint32_t get_entry_height() const { return entry_height; }
    /// @brief 网格列数（每行可放的子纹理数）
    uint32_t get_columns() const { return columns; }
    /// @brief 网格行数
    uint32_t get_rows() const { return rows; }
    /// @brief 槽位总数（列数 * 行数）
    uint32_t get_entry_count() const { return static_cast<uint32_t>(alloced.size()); }
    Format get_format() const { return format; }

    /// @brief 查询 entry 在 atlas 中的左上角像素坐标
    /// @return entry 属于本 atlas 且 atlas 已初始化时返回 true
    bool get_entry_origin(const TextureAtlasEntry &entry, uint32_t &out_x, uint32_t &out_y) const;

private:
    /// @brief 校验 entry 属于本 atlas 且已分配；失败抛 std::invalid_argument
    void validate_entry(const TextureAtlasEntry &entry) const;

    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t entry_width = 0;
    uint32_t entry_height = 0;
    uint32_t columns = 0;
    uint32_t rows = 0;
    Format format = Format::Undefined;
    TextureHandle atlas;
    TextureViewHandle atlas_view;
    /// @brief 按槽位下标保存已分配的 entry（未分配槽位的字段无意义）
    std::vector<TextureAtlasEntry> entries;
    /// @brief 每个槽位是否已分配
    std::vector<bool> alloced;
};
