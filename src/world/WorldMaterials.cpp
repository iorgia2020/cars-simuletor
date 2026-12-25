#include "world/WorldMaterials.h"

namespace gcs {

namespace {
const char* const kFiles[] = {
#define WORLD_TEXTURE(name, file) #file,
#include "worldtextures.inc"
#undef WORLD_TEXTURE
};
constexpr size_t kSlots = 64; // must match mTex in shaders/materials.hlsli
static_assert(std::size(kFiles) <= kSlots);
} // namespace

void WorldMaterials::init(Device& device, AssetManager& assets) {
    m_device = &device;
    for (const char* f : kFiles) m_textures.push_back(assets.texture(f));
}

void WorldMaterials::bind() {
    uint32_t table[kSlots] = {};
    for (size_t i = 0; i < m_textures.size(); i++) table[i] = m_textures[i]->srv;
    m_device->setObject(table, sizeof table);
}

} // namespace gcs
