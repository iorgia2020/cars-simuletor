// Boards with real names from the map: towns, directions, harbours, beaches, sights, shops, petrol stations
#pragma once
#include "world/WorldCell.h"
#include <functional>
#include <string>
#include <unordered_map>

namespace gcs {

class SignFont { // places of the letters in the texture "signfont", made by tools/build_roadsigns.py
public:
    struct Letter {
        float advance = 0;
        float left = 0, top = 0, right = 0, bottom = 0; // from the line, in heights of the font
        float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    };
    void load();
    const Letter* letter(uint32_t code) const;
    float width(const std::string& text) const; // in heights of the font

private:
    std::unordered_map<uint32_t, Letter> m_letters;
};

// Euro per litre at a petrol station. product: 0 unleaded 95, 1 unleaded 100, 2 diesel, 3 gas
float fuelPrice(int product, uint32_t station);

// boards: seen by the shader of the street furniture, letters: painted on them. Objects that belong to the signs (petrol stations) are added to the square
void buildSigns(gr::Cell2& cell, const SignFont& font, const std::function<std::string(uint32_t)>& text, MeshData& boards, MeshData& letters);

} // namespace gcs
