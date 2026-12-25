// The map file: 2048 m squares with heights, land use, satellite colours, roads and buildings, plus the road graph of the region
#pragma once
#include "core/Files.h"
#include "world/map/CellBuilder.h"
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace gcs {

struct Place { // from OpenStreetMap: towns, villages, sights
    std::string name, english, kind;
    double x = 0, z = 0;
    float weight = 0;
    bool lived() const { return kind == "city" || kind == "town" || kind == "village" || kind == "hamlet"; }
    const std::string& title(bool inEnglish) const { return inEnglish && !english.empty() ? english : name; }
};

class MapFile {
public:
    ~MapFile() { close(); }
    bool open(const std::string& path, std::string& error); // "<name>.map", further parts "<name>-1.map", "<name>-2.map" ...
    void close();
    Bytes section(const std::string& name);
    Bytes satellitePicture(int column, int row); // WebP, empty when there is none
    std::vector<uint8_t> landUse(int column, int row); // 128 x 128 kinds of land
    bool covers(double x, double z) const; // is this place on the map? A small edition of the game has only a part of Greece
    std::string roadName(uint32_t edge) const;
    std::string text(uint32_t number) const { return number < m_names.size() ? m_names[number] : std::string(); } // of a sign
    const std::vector<Place>& places() const { return m_places; }
    const gr::Core& core() const { return m_core; }
    gr::Core& core() { return m_core; }

private:
    struct Part {
        void* handle;
        uint64_t start, size;
    };
    struct Section {
        uint64_t offset, compressed, size;
    };
    bool readRaw(uint64_t offset, uint8_t* out, uint64_t size);
    bool readBlock(uint64_t offset, uint32_t compressed, uint32_t size, Bytes& out);

    std::vector<Part> m_parts;
    std::map<std::string, Section> m_sections;
    std::vector<std::string> m_names;
    std::vector<Place> m_places;
    gr::Core m_core;
};

} // namespace gcs
