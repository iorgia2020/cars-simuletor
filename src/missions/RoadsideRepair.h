// Repairs beside the road, step by step: the player goes to the place, holds a key, the work goes on while it is held
#pragma once
#include <vector>

namespace gcs {

enum class RepairPlace { Hood, Trunk, Wheel, Filler };
struct RepairStep {
    const char *greek, *english;
    RepairPlace place;
    float seconds;
    const char* how; // movement: crouch, bend, stand, table
    bool open = false; // hood or trunk must stand open
};

class RoadsideRepair {
public:
    enum class Kind { None, Tyre, Engine, Water, Fuel };
    void begin(Kind k, int wheel = 0);
    void cancel() { m_kind = Kind::None; }
    bool active() const { return m_kind != Kind::None; }
    Kind kind() const { return m_kind; }
    int wheel() const { return m_wheel; }
    const RepairStep& step() const { return steps(m_kind)[size_t(m_step)]; }
    int number() const { return m_step; }
    int count() const { return int(steps(m_kind).size()); }
    float progress() const { return m_time / step().seconds; }
    // The key is held at the right place. True when the last step is done
    bool work(float dt);
    static const std::vector<RepairStep>& steps(Kind k);
    static double price(Kind k); // of the spare part from the boot
    // How far the car is lifted at the wheel now, 0..1, and whether the wheel is off
    float lifted() const;
    bool wheelOff() const { return m_kind == Kind::Tyre && m_step == 4; }

private:
    Kind m_kind = Kind::None;
    int m_step = 0, m_wheel = 0;
    float m_time = 0;
};

} // namespace gcs
