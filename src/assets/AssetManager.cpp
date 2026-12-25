#include "assets/AssetManager.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include <cstring>

namespace gcs {

namespace {
struct DdsHeader { // with the DX10 extension
    uint32_t magic, size, flags, height, width, pitch, depth, mips, reserved[11];
    uint32_t pfSize, pfFlags, fourCC, bits, r, g, b, a;
    uint32_t caps, caps2, caps3, caps4, reserved2;
    uint32_t format, dimension, misc, layers, misc2;
};
static_assert(sizeof(DdsHeader) == 148, "header of DDS files");

[[noreturn]] void damaged(const std::string& path) {
    fatal("Ένα αρχείο του παιχνιδιού λείπει ή είναι χαλασμένο. Αποσυμπίεσε ξανά όλο τον φάκελο.\n"
          "A file of the game is missing or damaged. Unpack the whole folder again.\n\n" +
          path);
}
} // namespace

void AssetManager::init(Device& device, Jobs& jobs) {
    m_device = &device;
    m_jobs = &jobs;
}

void AssetManager::destroy() { m_items.clear(); }

const Texture* AssetManager::texture(const std::string& name) {
    auto& item = m_items[name];
    if (!item) {
        item = std::make_unique<Item>();
        item->name = name;
    }
    return &item->texture;
}

void AssetManager::load(const std::function<void(float)>& progress) {
    std::vector<Item*> todo;
    for (auto& i : m_items)
        if (!i.second->loaded) todo.push_back(i.second.get());
    size_t group = size_t(std::max(m_jobs->threads(), 1)) + 1;
    for (size_t first = 0; first < todo.size(); first += group) {
        size_t n = std::min(group, todo.size() - first);
        std::vector<Bytes> file(n);
        m_jobs->parallelFor(int(n), [&](int i) { files::read(files::data("textures/" + todo[first + size_t(i)]->name + ".dds"), file[size_t(i)]); });
        m_device->begin();
        for (size_t i = 0; i < n; i++) create(*todo[first + i], file[i]);
        if (progress)
            progress(float(first + n) / float(todo.size())); // draws the loading picture and ends the frame
        else
            m_device->end(false);
    }
}

void AssetManager::create(Item& item, const Bytes& file) {
    std::string path = "data/textures/" + item.name + ".dds";
    DdsHeader h;
    if (file.size() < sizeof h) damaged(path);
    memcpy(&h, file.data(), sizeof h);
    if (h.magic != 0x20534444 || h.fourCC != 0x30315844) damaged(path);
    TextureDesc d;
    d.width = h.width;
    d.height = h.height;
    d.mips = std::max(1u, h.mips);
    d.layers = std::max(1u, h.layers);
    d.array = d.layers > 1;
    d.format = DXGI_FORMAT(h.format);
    d.name = item.name.c_str();
    item.texture = m_device->createTexture(d);
    size_t at = sizeof h;
    uint32_t block = 1, bytes = Device::bytesPerBlock(d.format, block);
    for (uint32_t l = 0; l < d.layers; l++)
        for (uint32_t m = 0; m < d.mips; m++) {
            uint32_t w = std::max(1u, d.width >> m), rowsPixels = std::max(1u, d.height >> m);
            uint32_t row = (w + block - 1) / block * bytes, rows = (rowsPixels + block - 1) / block;
            if (at + size_t(row) * rows > file.size()) damaged(path);
            m_device->copyToTexture(item.texture, m, l, file.data() + at, row, rows);
            at += size_t(row) * rows;
        }
    m_bytes += at;
    m_device->transition(item.texture, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    item.loaded = true;
}

Model AssetManager::model(const std::string& name) {
    std::string shown = "data/" + name + ".gcm";
    Bytes f;
    if (!files::read(files::data(name + ".gcm"), f) || f.size() < 20) damaged(shown);
    uint32_t head[5]; // "GCSM", version, parts, vertices, indices
    memcpy(head, f.data(), 20);
    struct PartRecord {
        char name[48], material[48];
        uint32_t firstIndex, indexCount, firstVertex, vertexCount;
        float lo[3], hi[3], extra[4];
    };
    size_t need = 20 + size_t(head[2]) * sizeof(PartRecord) + size_t(head[3]) * sizeof(Vertex) + size_t(head[4]) * 4;
    if (head[0] != 0x4D534347 || head[1] != 1 || f.size() != need) damaged(shown);
    Model m;
    const uint8_t* p = f.data() + 20;
    for (uint32_t i = 0; i < head[2]; i++, p += sizeof(PartRecord)) {
        PartRecord r;
        memcpy(&r, p, sizeof r);
        r.name[47] = r.material[47] = 0;
        if (size_t(r.firstIndex) + r.indexCount > head[4] || size_t(r.firstVertex) + r.vertexCount > head[3]) damaged(shown);
        ModelPart q;
        q.name = r.name;
        q.material = r.material;
        q.firstIndex = r.firstIndex;
        q.indexCount = r.indexCount;
        q.firstVertex = r.firstVertex;
        q.vertexCount = r.vertexCount;
        q.lo = {r.lo[0], r.lo[1], r.lo[2]};
        q.hi = {r.hi[0], r.hi[1], r.hi[2]};
        memcpy(q.extra, r.extra, sizeof q.extra);
        m.parts.push_back(std::move(q));
    }
    m.vertices.resize(head[3]);
    memcpy(m.vertices.data(), p, size_t(head[3]) * sizeof(Vertex));
    p += size_t(head[3]) * sizeof(Vertex);
    m.indices.resize(head[4]);
    memcpy(m.indices.data(), p, size_t(head[4]) * 4);
    return m;
}

} // namespace gcs
