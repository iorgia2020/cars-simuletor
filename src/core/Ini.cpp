#include "core/Ini.h"
#include "core/Files.h"
#include "core/Log.h"
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace gcs {

namespace {
std::string trimmed(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
} // namespace

bool Ini::load(const std::string& path) {
    m_path = path;
    if (!files::exists(path)) return false;
    parse(files::readText(path));
    return true;
}

void Ini::parse(const std::string& text) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        line = trimmed(line);
        if (line.empty()) continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trimmed(line.substr(1, line.size() - 2));
            continue;
        }
        size_t equals = line.find('=');
        if (equals != std::string::npos) m_sections[section][trimmed(line.substr(0, equals))] = trimmed(line.substr(equals + 1));
    }
}

bool Ini::save(const std::string& path) const {
    std::string out;
    for (const auto& s : m_sections) {
        out += "[" + s.first + "]\r\n";
        for (const auto& v : s.second) out += v.first + " = " + v.second + "\r\n";
        out += "\r\n";
    }
    return files::writeSafely(path, out.data(), out.size());
}

const std::string* Ini::find(const std::string& section, const std::string& name) const {
    auto s = m_sections.find(section);
    if (s == m_sections.end()) return nullptr;
    auto v = s->second.find(name);
    return v == s->second.end() ? nullptr : &v->second;
}

bool Ini::has(const std::string& section, const std::string& name) const { return find(section, name) != nullptr; }
std::string Ini::text(const std::string& section, const std::string& name, const std::string& otherwise) const {
    const std::string* v = find(section, name);
    return v ? *v : otherwise;
}
float Ini::number(const std::string& section, const std::string& name, float otherwise) const {
    const std::string* v = find(section, name);
    if (!v) return otherwise;
    char* end = nullptr;
    float f = strtof(v->c_str(), &end);
    return end == v->c_str() || f != f ? otherwise : f;
}
int Ini::integer(const std::string& section, const std::string& name, int otherwise) const { // not through a float: that has only 24 bits, a date needs more
    const std::string* v = find(section, name);
    if (!v) return otherwise;
    char* end = nullptr;
    const double d = std::strtod(v->c_str(), &end);
    return end == v->c_str() || !(std::fabs(d) < 2147483647.0) ? otherwise : int(d);
}
bool Ini::flag(const std::string& section, const std::string& name, bool otherwise) const { return number(section, name, otherwise ? 1.0f : 0.0f) != 0; }
std::vector<std::string> Ini::names(const std::string& section) const {
    std::vector<std::string> r;
    if (auto s = m_sections.find(section); s != m_sections.end())
        for (auto& [name, value] : s->second) r.push_back(name);
    return r;
}

std::vector<float> Ini::numbers(const std::string& section, const std::string& name) const {
    std::vector<float> out;
    const std::string* v = find(section, name);
    if (!v) return out;
    const char* p = v->c_str();
    while (*p) {
        char* end = nullptr;
        float f = strtof(p, &end);
        if (end == p) {
            p++;
            continue;
        }
        out.push_back(f);
        p = end;
    }
    return out;
}

void Ini::set(const std::string& section, const std::string& name, const std::string& value) { m_sections[section][name] = value; }
void Ini::set(const std::string& section, const std::string& name, float value) { m_sections[section][name] = format("%g", double(value)); }
void Ini::set(const std::string& section, const std::string& name, int value) { m_sections[section][name] = std::to_string(value); }
void Ini::set(const std::string& section, const std::string& name, bool value) { m_sections[section][name] = value ? "1" : "0"; }

float Ini::need(const std::string& section, const std::string& name) const {
    if (!find(section, name)) fatal("The file " + m_path + " has no line \"" + name + "\" in [" + section + "].");
    return number(section, name);
}
std::vector<float> Ini::needAll(const std::string& section, const std::string& name, size_t count) const {
    std::vector<float> v = numbers(section, name);
    if (v.size() < count) fatal("The file " + m_path + ": \"" + name + "\" in [" + section + "] needs " + std::to_string(count) + " numbers.");
    return v;
}

} // namespace gcs
