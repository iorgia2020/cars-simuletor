#include "app/Script.h"
#include "core/Log.h"
#include <cstdlib>
#include <sstream>

namespace gcs {

float Script::number(const Arguments& a, size_t i, float otherwise) { return i < a.size() ? strtof(a[i].c_str(), nullptr) : otherwise; }
double Script::real(const Arguments& a, size_t i, double otherwise) { return i < a.size() ? strtod(a[i].c_str(), nullptr) : otherwise; }

void Script::step() {
    if (m_wait > 0) {
        m_wait--;
        return;
    }
    m_break = false;
    while (m_next < m_lines.size() && m_wait <= 0 && !m_break) {
        std::istringstream line(m_lines[m_next++]);
        std::string name, word;
        line >> name;
        Arguments a;
        while (line >> word) a.push_back(word);
        auto it = m_commands.find(name);
        if (it == m_commands.end()) {
            log::warn("script: unknown command \"%s\"", name.c_str());
            continue;
        }
        it->second(a);
    }
}

} // namespace gcs
