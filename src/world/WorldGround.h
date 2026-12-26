// The map as the wheels and the physics feel it: heights, kerbs, bridges, kinds of ground, walls
#pragma once
#include "physics/PhysicsWorld.h"
#include "world/WorldManager.h"

namespace gcs {

class WorldGround final : public GroundSurface {
public:
    void init(WorldManager& map, PhysicsWorld& physics) { m_map = &map, m_physics = &physics; }
    // Keeps the squares around the car in the physics. True when the ground under the car is there.
    bool update(DVec3 centre, const DVec3* walker = nullptr); // walker: a person who is on foot, needs ground too
    bool there(DVec3 p) const { return find(p.x, p.z) != nullptr; }
    void clear();

    void prepare(int wheel, DVec3 centre, float radius) override;
    GroundPoint at(int wheel, double x, double z, double below) const override;
    float toRoad(double x, double z) const; // distance to the edge of the road, negative on it

private:
    struct Square {
        std::shared_ptr<WorldCell> cell;
        uint32_t land = UINT32_MAX, structure = UINT32_MAX;
    };
    struct Deck { // bridge under a wheel
        bool there = false;
        DVec3 point;
        Vec3 normal;
    };
    const WorldCell* find(double x, double z) const;
    WorldManager* m_map = nullptr;
    PhysicsWorld* m_physics = nullptr;
    std::vector<Square> m_squares;
    Deck m_deck[4];
};

} // namespace gcs
