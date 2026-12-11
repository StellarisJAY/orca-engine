#include "aabb.h"

bool AABB::intersects(const AABB &other) const
{
    const Vector3 max = position + size;
    const Vector3 min = position - size;
    const Vector3 other_max = other.position + other.size;
    const Vector3 other_min = other.position - other.size;
    return max >= other_min && other_max >= min;
}

bool AABB::encloses(const AABB &other) const
{
    const Vector3 max = position + size;
    const Vector3 min = position - size;
    const Vector3 other_max = other.position + other.size;
    const Vector3 other_min = other.position - other.size;
    return other_min > min && other_max < max;
}

AABB AABB::merge(const AABB &other) const
{
    const Vector3 max = position + size;
    const Vector3 min = position - size;
    const Vector3 other_max = other.position + other.size;
    const Vector3 other_min = other.position - other.size;
    const Vector3 merged_max = std::max(max, other_max);
    const Vector3 merged_min = std::min(min, other_min);

    const Vector3 merged_center = (merged_max + merged_min) / 2.0;
    const Vector3 merged_size = merged_max - merged_center;
    return AABB(merged_center, merged_size);
}

void AABB::merge_with(const AABB &other)
{
    *this = merge(other);
}

AABB AABB::intersection(const AABB &other) const
{
    const Vector3 max = position + size;
    const Vector3 min = position - size;
    const Vector3 other_max = other.position + other.size;
    const Vector3 other_min = other.position - other.size;
    
    if (max >= other_min && other_max >= min)
    {
        const Vector3 intersection_min = std::max(min, other_min);
        const Vector3 intersection_max = std::min(max, other_max);
        const Vector3 center = (intersection_min + intersection_max) / 2.0;
        return AABB(center, intersection_max - center);
    }
    else
    {
        return AABB(Vector3::ZERO, Vector3::ZERO);
    }
}

bool AABB::ray_intersects(const Vector3 &from_pos, const Vector3 &direction) const
{
    return false;
}

bool AABB::ray_intersection(const Vector3 &from_pos, const Vector3 &direction, bool *inclusive, Vector3 *intercection_pos) const
{
    return false;
}
