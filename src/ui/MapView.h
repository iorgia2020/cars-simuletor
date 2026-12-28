// A moving map with the real roads around the car, for the corner of the picture and the screen in the car
#pragma once
#include "core/Jobs.h"
#include "navigation/NavigationSystem.h"
#include "ui/UiDraw.h"
#include "world/MapFile.h"
#include <memory>
#include <mutex>

namespace gcs {

class MapView {
public:
    void init(Device& device, Jobs& jobs, MapFile& map);
    void destroy() { m_picture = Texture(); }
    void update(DVec3 car); // inside a frame: loads the surroundings on a worker thread when they are needed
    // heading up; metres: from the middle to the upper edge
    void draw(UiDraw& d, float x, float y, float w, float h, DVec3 car, float heading, float metres, float arrow, float alpha = 1);
    std::string street;   // name of the road under the car
    std::string place;    // nearest town or village
    int limit = 50;       // km/h on this road
    bool unpaved = false;
    std::shared_ptr<const Route> route; // drawn on the map
    float routeAt = 0;            // m of it are behind the car
    bool finish = false;          // its end is a finish line
    struct Mark {
        DVec3 at;
        Vec3 colour;
        float size = 1;
    };
    std::vector<Mark> marks; // other players, things to do

private:
    struct Road {
        int kind;
        std::vector<Vec2> p; // metres from the middle of the piece
        Vec2 lo, hi;
    };
    struct Piece {
        double x = 0, z = 0; // middle
        std::vector<Road> roads;
        std::vector<uint8_t> picture;
    };
    void build(Piece& p) const; // worker thread
    Device* m_device = nullptr;
    Jobs* m_jobs = nullptr;
    MapFile* m_map = nullptr;
    std::shared_ptr<Piece> m_now;
    std::mutex m_mutex;
    std::shared_ptr<Piece> m_next;
    bool m_loading = false;
    Texture m_picture;
    int m_wait = 0;
};

} // namespace gcs
