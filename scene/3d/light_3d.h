#pragma once

#include "visual_instance_3d.h"
#include "math/color.h"
#include "rendering_server.h"

class Light3D : public VisualInstance3D
{
public:
    enum LightType: uint32_t
    {
        DIRECTIONAL,
        SPOT_LIGHT,
        POINT_LIGHT
    };

private:
    /// @brief 类型
    LightType type = LightType::DIRECTIONAL;
    /// @brief 颜色
    Color color;
    /// @brief 方向
    Vector3 direction;
    /// @brief 是否有阴影
    bool shadow = false;
    /// @brief 强度
    float intensity = 1.0f;
    /// @brief 最远距离
    float distance = 5.0f;

protected:
    RID rid;

public:
    void set_color(const Color &color) { this->color = color; }
    void set_shadow(bool shadow) { this->shadow = shadow; }
    void set_direction(const Vector3 &direction) { this->direction = direction; }
    void set_intensity(float value) { intensity = value; }
    void set_distance(float distance) { this->distance = distance; }
    void set_type(LightType type) { this->type = type; }
    float get_intensity() const { return intensity; }

    void _notification(int what) override
    {
        VisualInstance3D::_notification(what);
        RenderingServer *rendering_server = RenderingServer::get_singleton();
        switch (what)
        {
        case NOTIFICATION_ENTER_TREE:
            rid = rendering_server->create_light();
            rendering_server->set_light_type(rid, static_cast<uint32_t>(type));
            rendering_server->set_light_transform(rid, get_global_transform());
            rendering_server->set_light_color(rid, color);
            rendering_server->set_light_intensity(rid, intensity);
            rendering_server->set_light_cast_shadow(rid, shadow);
            rendering_server->set_light_direction(rid, direction);
            rendering_server->set_light_distance(rid, distance);
            rendering_server->set_light_scene(rid, get_world()->get_scene());
            break;
        case NOTIFICATION_EXIT_TREE:
            rendering_server->free(rid);
            rid = 0;
            break;
        case NOTIFICATION_TRANSFORM_CHANGE:
            if(rid != 0)
            {
                rendering_server->set_light_transform(rid, get_global_transform());
            }
            break;
        }
    }
};