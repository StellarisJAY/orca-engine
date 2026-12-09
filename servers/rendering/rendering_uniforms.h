#pragma once
#include <cstdint>
#include "math/math_defs.h"

/// @brief 帧全局uniforms
/// @brief group=0, binding=0
struct alignas(16) FrameUniforms
{
    real_t view[16];                  // offset 0,   size 64
    real_t projection[16];            // offset 64,  size 64
    real_t camera_position[4];        // offset 128, xyz + 0
    real_t ambient_color_strength[4]; // offset 144, rgb+strength
    real_t screen_size[2];            // offset 160, wh
}; // size 176
static_assert(sizeof(FrameUniforms) == 176);

/// @brief 物体uniforms
/// @brief group=0, binding=1
struct alignas(16) ObjectUniforms
{
    real_t model[16]; // offset 0, size 64
}; // size 64
static_assert(sizeof(ObjectUniforms) == 64);

/// @brief 物体材质uniforms
/// @brief group=1, binding=0
struct alignas(16) MaterialUniforms
{
    real_t albedo[4] = {0};      // offset 0
    real_t metalic = 0;          // offset 16
    real_t roughness = 0;        // offset 32
    real_t parallax_scale = 1.0; // offset 48
    real_t normal_scale = 1.0;   // offset 64
    real_t uv_scale[2] = {1.0};  // offset 80
    real_t ao_strength = 1.0;    // offset 112
    uint32_t parallax_flip = 1;  // offset 128
    int32_t texture_mask = 0;    // offset 144
};
static_assert(sizeof(MaterialUniforms) == 64);

static constexpr uint32_t MAX_LIGHTS = 128;

/// @brief 灯光uniforms, 多灯光聚合 group=3, binding=0
struct alignas(16) LightUniforms
{
    /// @brief 灯光位置
    real_t light_position[4 * MAX_LIGHTS] = {0}; // x,y,z,0

    /// @brief 颜色+强度
    real_t light_color_intensity[4 * MAX_LIGHTS] = {0}; // rgb+intensity

    /// @brief 方向+最大距离
    real_t light_direction_distance[4 * MAX_LIGHTS] = {0}; // x,y,z,d

    /// @brief 开关标记 + 类型标记 + 是否开启阴影 + 阴影深度图id
    uint32_t flags[4 * MAX_LIGHTS] = {0}; // on/off + type + cast_shadow + depth map

    real_t lights_args[4 * MAX_LIGHTS] = {0}; // 自定义参数，不同类型灯光可能不同

    /// @brief 灯光空间变换，用于阴影采样
    real_t lights_view[16 * MAX_LIGHTS] = {0};
    /// @brief 灯光投影变换，用于阴影采样
    real_t lights_projection[16 * MAX_LIGHTS] = {0};
};

static_assert(sizeof(LightUniforms) == 26624);

constexpr static uint32_t DEPTH_MAP_ATLAS_SIZE = 2048;
constexpr static uint32_t DEPTH_MAP_W = 512, DEPTH_MAP_H = 512;

struct alignas(16) ShadowUniforms
{
    real_t light_space_matrix[16]; // offset 0
    real_t projection[16];         // offset 64
}; // size 128
static_assert(sizeof(ShadowUniforms) == 128);

struct alignas(16) SkyboxFrameUniforms
{
    real_t view[16];       // offset 0
    real_t projection[16]; // offset 64
}; // size 128


static constexpr uint32_t SSAO_SAMPLES = 64;

/// @brief SSAO uniforms
struct alignas(16) SSAOUniforms
{
    /// @brief 半球体随机采样点
    real_t kernels[SSAO_SAMPLES * 4] = {0};
};