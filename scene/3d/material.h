#pragma once

#include "material/material.h"
#include "rendering_server.h"
#include "texture/image_texture.h"

class MaterialSync
{
private:
    static Ref<ImageTexture> default_normal;
    static Ref<ImageTexture> default_white;
    static Ref<ImageTexture> default_black;
    static Ref<StandardMaterial> default_material;

public:
    static void upload(Ref<StandardMaterial> material);
    static Ref<StandardMaterial> get_default_material();
};

inline Ref<StandardMaterial> MaterialSync::default_material;
inline Ref<ImageTexture> MaterialSync::default_normal = ImageTexture::get_default_normal(1024, 1024);
inline Ref<ImageTexture> MaterialSync::default_white = ImageTexture::get_default_white(1024, 1024, 1);
inline Ref<ImageTexture> MaterialSync::default_black = ImageTexture::get_default_zeros(1024, 1024, 1);

inline Ref<StandardMaterial> MaterialSync::get_default_material()
{
    if (default_material.is_valid())
        return default_material;
    default_material = Ref(memnew(StandardMaterial));
    default_material->set_albedo(Color{255, 255, 255});
    default_material->set_metallic(0.0);
    default_material->set_roughness(0.5);
    return default_material;
}

inline void MaterialSync::upload(Ref<StandardMaterial> material)
{
    auto rendering_server = RenderingServer::get_singleton();
    if (material->get_rid() == 0)
    {
        auto textures = material->get_texture_slots();

        for (uint32_t slot = 0; slot < textures.size(); slot++)
        {
            auto texture = textures[slot];
            if (texture.is_valid())
                continue;

            switch (slot)
            {
            case TextureSlotAlbedo:
                textures[slot] = default_white;
                break;
            case TextureSlotNormal:
                textures[slot] = default_normal;
                break;
            case TextureSlotMetallic:
                textures[slot] = default_black;
                break;
            case TextureSlotRoughness:
                textures[slot] = default_white;
                break;
            case TextureSlotAO:
                textures[slot] = default_black;
                break;
            case TextureSlotHeight:
                textures[slot] = default_white;
                break;
            }
        }

        std::vector<RID> texture_rids;
        uint32_t slot = -1;
        int32_t slot_mask = 0;
        for (auto texture : textures)
        {
            slot++;
            if (texture->get_rid() != 0)
            {
                texture_rids.push_back(texture->get_rid());
                continue;
            }
            slot_mask |= 1 << slot;
            const bool gen_mipmap = texture->is_gen_mipmap();
            RID rid = rendering_server->create_texture_2d(texture->get_width(), texture->get_height(), texture->get_channels(), texture->is_srgb(), gen_mipmap);
            texture->set_rid(rid);
            rendering_server->set_texture_sampler(rid, texture->is_repeat(), texture->is_linear_filter());
            rendering_server->write_texture(rid, 0, 0, 0, texture->get_width(), texture->get_height(), texture->get_pixels());
            if (gen_mipmap)
                rendering_server->generate_texture_mipmap(rid);
            texture_rids.push_back(rid);
        }

        RID rid = rendering_server->create_material_with_texture(texture_rids, slot_mask);
        material->set_rid(rid);
        material->mark_dirty(true);
    }

    if (material->is_dirty())
    {
        rendering_server->set_material_albedo(material->get_rid(), material->get_albedo());
        rendering_server->set_material_metallic(material->get_rid(), material->get_metallic());
        rendering_server->set_material_roughness(material->get_rid(), material->get_roughenss());
    }
}