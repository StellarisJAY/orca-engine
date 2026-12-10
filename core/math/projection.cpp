#include "projection.h"
#include "math_funcs.h"

Projection Projection::create_orthogonal(real_t left, real_t right, real_t bottom, real_t top, real_t near, real_t far, bool flip_y)
{
    Projection orthogonal;
    orthogonal.columns[0].x = 2 / (right-left);
    orthogonal.columns[1].y = 2 / (top - bottom);
    orthogonal.columns[2].z = -2 / (far - near);
    orthogonal.columns[3] = {-(right+left)/(right-left), -(top+bottom)/(top-bottom), -(far+near)/(far-near), 1};
    if (flip_y)
    {
        // 翻转 NDC 的 y 轴：等价于对整个矩阵左乘 diag(1, -1, 1, 1)，
        // 即取反第二行（每列的 y 分量）。默认 false 时矩阵保持不变。
        for (int i = 0; i < 4; i++)
        {
            orthogonal.columns[i].y = -orthogonal.columns[i].y;
        }
    }
    return orthogonal;
}

Projection Projection::create_perspective(real_t fovy_deg, real_t aspect, real_t near, real_t far, bool flip_y)
{
    Projection perspective;
    const real_t tanHalfFov = Math::tan(Math::deg_to_rad(fovy_deg/2));
    perspective.columns[0].x = 1 / (aspect * tanHalfFov);
    perspective.columns[1].y = 1 / tanHalfFov;
    perspective.columns[2].z = (far + near) / (near - far);
    perspective.columns[2].w = -1;
    perspective.columns[3].z = 2*far*near / (near-far);
    perspective.columns[3].w = 0;
    if (flip_y)
    {
        // 同上：翻转 NDC 的 y 轴（透视矩阵只有 columns[1].y 非零，
        // 这里统一遍历以与正交投影保持同一套约定）。
        for (int i = 0; i < 4; i++)
        {
            perspective.columns[i].y = -perspective.columns[i].y;
        }
    }
    return perspective;
}

real_t Projection::get_fovy() const
{
    if(is_orthogonal()) return 0;
    // 取绝对值：flip_y 会把 columns[1].y 取反，但视场角本身不应变成负数。
    return Math::rad_to_deg(Math::atan(1 / Math::abs(columns[1].y))) * 2;
}

real_t Projection::get_near() const
{
    const real_t division = -2 / columns[2].z;
    const real_t sum = -division * columns[3].z;
    return (sum - division)/2;
}

real_t Projection::get_far() const
{
    const real_t division = -2 / columns[2].z;
    const real_t sum = -division * columns[3].z;
    return (sum + division)/2;
}

real_t Projection::get_aspect() const
{
    // 取绝对值：flip_y 只翻转 y 轴方向，宽高比应保持为正。
    return Math::abs(columns[1].y / columns[0].x); 
}

bool Projection::is_orthogonal() const
{
    return columns[3].w == 1;
}
