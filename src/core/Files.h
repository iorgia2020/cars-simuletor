// Files and folders. All paths are UTF-8.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gcs {

using Bytes = std::vector<uint8_t>;

std::wstring widen(std::string_view utf8);
std::string narrow(std::wstring_view utf16);

namespace files {
void init(const std::string& saveFolderOverride); // finds the folder of the program and the folder for saved games
const std::string& gameFolder();                  // where GreeceCarSimulator.exe is, ends with a slash
const std::string& saveFolder();                  // %LOCALAPPDATA%\GreeceCarSimulator, ends with a slash
std::string data(const std::string& name);        // <game folder>data/<name>

bool exists(const std::string& path);
bool read(const std::string& path, Bytes& out);
std::string readText(const std::string& path);
bool writeSafely(const std::string& path, const void* data, size_t size); // a crash while writing never damages the old file
bool makeFolder(const std::string& path);
} // namespace files

} // namespace gcs
