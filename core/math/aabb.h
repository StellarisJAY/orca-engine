#pragma once
#include "vector3.h"
#include "math_funcs.h"

/// @brief AABB包围盒
struct AABB
{
    /// @brief 包围盒中心
    Vector3 position;
    /// @brief 包围盒x,y,z方向长度
    Vector3 size;

    AABB(const Vector3 &position, const Vector3 &size) : position(position), size(size)
    {
        if (size.x < 0 || size.y < 0 || size.z < 0)
        {
            abs();
        }
    }
    AABB(const AABB &other) : position(other.position), size(other.size)
    {
        if (size.x < 0 || size.y < 0 || size.z < 0)
        {
            abs();
        }
    }

    bool has_volume() const { return size.x > 0 && size.y > 0 && size.z > 0; }
    bool has_surface() const { return (size.x > 0 && size.y > 0) || (size.x > 0 && size.z > 0) || (size.y > 0 && size.z > 0); }
    real_t get_volume() const { return size.x * size.y * size.z * 8.0; }

    const Vector3 &get_position() const { return position; }
    const Vector3 &get_size() const { return size; }
    void set_position(const Vector3 &pos) { position = pos; }
    void set_size(const Vector3 &size)
    {
        this->size = size;
        if (size.x < 0 || size.y < 0 || size.z < 0)
        {
            abs();
        }
    }

    void abs()
    {
        size = size.abs();
    }

    bool is_equal_approx(const AABB &other) const { return position.is_equal_approx(other.position) && size.is_equal_approx(other.size); }
    bool is_same(const AABB &other) const { return position.is_same(other.position) && size.is_same(other.size); }

    constexpr bool operator==(const AABB &other) { return position == other.position && size == other.size; }
    constexpr bool operator!=(const AABB &other) { return position != other.position || size != other.size; }

    /// @brief 与other有重叠
    bool intersects(const AABB &other) const;
    /// @brief other是否被完全包围
    bool encloses(const AABB &other) const;
    /// @brief 返回与other的并集
    AABB merge(const AABB &other) const;
    /// @brief 与other合并
    void merge_with(const AABB &other);
    /// @brief 与other的交集, 如果没有重叠部分返回0
    AABB intersection(const AABB &other) const;
    /// @brief 射线相交判断
    /// @param from_pos 射线起点
    /// @param direction 射线方向
    bool ray_intersects(const Vector3 &from_pos, const Vector3 &direction) const;

    /// @brief 射线检测
    /// @param from_pos 射线起点
    /// @param direction 射线方向
    /// @param inclusive 返回射线起点是否被包围
    /// @param intersection_pos 返回射线与包围盒交点
    /// @return 是否相交
    bool ray_intersection(const Vector3 &from_pos, const Vector3 &direction, bool *inclusive, Vector3 *intersection_pos) const;
};
