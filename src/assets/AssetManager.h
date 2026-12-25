// Textures (DDS) and models from the data folder. Files are read by worker threads, the loading picture keeps moving.
#pragma once
#include "core/Files.h"
#include "render/Device.h"
#include "render/FrameData.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gcs {

class Jobs;

struct ModelPart {
    std::string name, material;
    uint32_t firstIndex = 0, indexCount = 0, firstVertex = 0, vertexCount = 0;
    Vec3 lo, hi;
    float extra[4] = {};
};
struct Model { // *.gcm
    std::vector<ModelPart> parts;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices; // counted from the first vertex of the part
};

class AssetManager {
public:
    void init(Device& device, Jobs& jobs);
    void destroy();
    // Textures are ordered first and loaded together; the pointer stays valid, its number (srv) is known after load()
    const Texture* texture(const std::string& name); // data/textures/<name>.dds
    void load(const std::function<void(float)>& progress);
    static Model model(const std::string& name); // data/<name>.gcm; ends the game with a message when it is damaged
    uint64_t textureBytes() const { return m_bytes; }

private:
    struct Item {
        std::string name;
        Texture texture;
        bool loaded = false;
    };
    void create(Item& item, const Bytes& file);

    Device* m_device = nullptr;
    Jobs* m_jobs = nullptr;
    std::map<std::string, std::unique_ptr<Item>> m_items;
    uint64_t m_bytes = 0;
};

} // namespace gcs
