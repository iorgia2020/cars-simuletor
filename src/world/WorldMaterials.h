// All textures of the landscape in one table that every shader of the map can read
#pragma once
#include "assets/AssetManager.h"

namespace gcs {

class WorldMaterials {
public:
    void init(Device& device, AssetManager& assets);
    void bind(); // makes the table readable for the next draw calls

private:
    Device* m_device = nullptr;
    std::vector<const Texture*> m_textures;
};

} // namespace gcs
