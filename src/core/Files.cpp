#include "core/Files.h"
#include <windows.h>
#include <cstring>
#include <shlobj.h>
#include <zstd.h>

namespace gcs {

std::wstring widen(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string narrow(std::wstring_view w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

namespace files {
namespace {
std::string g_game, g_save;

void useForwardSlashes(std::string& s) {
    for (char& c : s)
        if (c == '\\') c = '/';
    if (!s.empty() && s.back() != '/') s += '/';
}
} // namespace

void init(const std::string& saveFolderOverride) {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
    g_game = narrow(path.substr(0, path.find_last_of(L"\\/") + 1));
    useForwardSlashes(g_game);

    if (!saveFolderOverride.empty()) {
        g_save = saveFolderOverride;
    } else {
        PWSTR folder = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &folder)))
            g_save = narrow(folder) + "/GreeceCarSimulator";
        else
            g_save = g_game + "saves"; // no user profile (rare): keep everything next to the program
        CoTaskMemFree(folder);
    }
    useForwardSlashes(g_save);
    makeFolder(g_save);
}

const std::string& gameFolder() { return g_game; }
const std::string& saveFolder() { return g_save; }
std::string data(const std::string& name) { return g_game + "data/" + name; }

static bool there(const std::string& path) { return GetFileAttributesW(widen(path).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool exists(const std::string& path) { return there(path) || there(path + ".zst"); }

static bool readPlain(const std::string& path, Bytes& out) {
    HANDLE f = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    out.resize(size_t(size.QuadPart));
    size_t done = 0;
    while (done < out.size()) {
        DWORD n = 0;
        if (!ReadFile(f, out.data() + done, DWORD(std::min<size_t>(out.size() - done, 1u << 30)), &n, nullptr) || n == 0) break;
        done += n;
    }
    CloseHandle(f);
    return done == out.size();
}
// Models lie sorted in the download (tools/build_download.py, `ordered`): the first bytes of all corners, then all second bytes and so on, mostly as
// the difference to the corner before. That packs to almost half the size. "GCSP", size, number of pieces; for each piece: bytes in a row (+ 256: no differences), length
static bool putBack(Bytes& data) {
    const auto word = [&](size_t at) { uint32_t v; std::memcpy(&v, data.data() + at, 4); return v; };
    if (data.size() < 12 || word(0) != 0x50534347) return true;
    const size_t size = word(4), pieces = word(8);
    size_t from = 12 + pieces * 8, to = 0;
    if (from + size != data.size()) return false;
    Bytes out(size);
    for (size_t k = 0; k < pieces; k++) {
        const bool whole = word(12 + k * 8) & 256;
        const size_t row = word(12 + k * 8) & 255, length = word(16 + k * 8);
        if (!row || length > size - to || length % row || (row > 1 && row % 4)) return false;
        const uint8_t* q = reinterpret_cast<const uint8_t*>(data.data()) + from;
        uint8_t* o = reinterpret_cast<uint8_t*>(out.data()) + to;
        const size_t rows = length / row;
        if (row == 1) std::memcpy(o, q, length);
        else
            for (size_t c = 0; c < row; c++, q += rows)
                for (size_t i = 0; i < rows; i++) o[i * row + c] = q[i];
        if (row == 4) { // corners of the triangles: the way to the next one, its sign in the lowest bit
            uint32_t last = 0, v;
            for (size_t i = 0; i < rows; i++) std::memcpy(&v, o + i * 4, 4), last += (v >> 1) ^ (0u - (v & 1)), std::memcpy(o + i * 4, &last, 4);
        } else if (row > 1 && !whole)
            for (size_t i = row; i < length; i++) o[i] ^= o[i - row];
        from += length, to += length;
    }
    data = std::move(out);
    return to == size;
}
bool read(const std::string& path, Bytes& out) { // or the same file packed with zstd, as in the download: name.gcm.zst
    if (readPlain(path, out)) return true;
    Bytes packed;
    if (!readPlain(path + ".zst", packed)) return false;
    const unsigned long long size = ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN || size > (1ull << 31)) return false;
    out.resize(size_t(size));
    return ZSTD_decompress(out.data(), out.size(), packed.data(), packed.size()) == size && putBack(out);
}

std::string readText(const std::string& path) {
    Bytes b;
    if (!read(path, b)) return {};
    return std::string(b.begin(), b.end());
}

bool makeFolder(const std::string& path) {
    std::wstring w = widen(path);
    for (size_t i = 1; i <= w.size(); i++)
        if (i == w.size() || w[i] == L'/' || w[i] == L'\\') {
            std::wstring part = w.substr(0, i);
            if (part.size() > 2) CreateDirectoryW(part.c_str(), nullptr);
        }
    DWORD a = GetFileAttributesW(w.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

bool writeSafely(const std::string& path, const void* data, size_t size) {
    std::wstring target = widen(path), temp = target + L".tmp";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    bool ok = WriteFile(f, data, DWORD(size), &n, nullptr) && n == size && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok) ok = MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}

} // namespace files
} // namespace gcs
