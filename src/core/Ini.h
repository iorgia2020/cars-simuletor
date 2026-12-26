// Text files with [sections] and name = value lines: data of the cars and the settings of the player
#pragma once
#include <map>
#include <string>
#include <vector>

namespace gcs {

class Ini {
public:
    bool load(const std::string& path); // false when there is no such file
    void parse(const std::string& text);
    bool save(const std::string& path) const;

    bool has(const std::string& section, const std::string& name) const;
    std::string text(const std::string& section, const std::string& name, const std::string& otherwise = "") const;
    float number(const std::string& section, const std::string& name, float otherwise = 0) const;
    int integer(const std::string& section, const std::string& name, int otherwise = 0) const;
    bool flag(const std::string& section, const std::string& name, bool otherwise = false) const;
    std::vector<float> numbers(const std::string& section, const std::string& name) const; // separated by spaces or commas
    std::vector<std::string> names(const std::string& section) const;

    void set(const std::string& section, const std::string& name, const std::string& value);
    void set(const std::string& section, const std::string& name, float value);
    void set(const std::string& section, const std::string& name, int value);
    void set(const std::string& section, const std::string& name, bool value);

    // For files the game cannot run without: a missing number is an error, not a silent zero
    float need(const std::string& section, const std::string& name) const;
    std::vector<float> needAll(const std::string& section, const std::string& name, size_t count) const;

private:
    const std::string* find(const std::string& section, const std::string& name) const;
    std::map<std::string, std::map<std::string, std::string>> m_sections;
    std::string m_path;
};

} // namespace gcs
