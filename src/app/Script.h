// Commands for automated tests, pictures and videos, for example:  --do "camera 1764 82462 40 90 -8; time 9.5; wait 30; shot a.png"
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace gcs {

class Script {
public:
    using Arguments = std::vector<std::string>;
    void add(const std::string& name, std::function<void(const Arguments&)> f) { m_commands[name] = std::move(f); }
    void load(const std::vector<std::string>& lines) { m_lines = lines; }
    void waitFrames(int n) { m_wait = n; }
    void endFrame() { m_break = true; } // the next command in the very next frame
    void again() { m_next--, m_wait = 1; } // the same command once more in a later frame
    bool finished() const { return m_next >= m_lines.size() && m_wait <= 0; }
    void step(); // once per frame: runs commands until one of them waits
    static float number(const Arguments& a, size_t i, float otherwise = 0);
    static double real(const Arguments& a, size_t i, double otherwise = 0);

private:
    std::map<std::string, std::function<void(const Arguments&)>> m_commands;
    std::vector<std::string> m_lines;
    size_t m_next = 0;
    int m_wait = 0;
    bool m_break = false;
};

} // namespace gcs
