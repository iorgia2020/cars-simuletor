#include "core/Log.h"
#include "core/Files.h"
#include <windows.h>
#include <dbghelp.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

#ifndef GAME_VERSION
#define GAME_VERSION "?"
#endif

namespace gcs {
std::string format(const char* f, ...);
namespace {

HANDLE g_file = INVALID_HANDLE_VALUE;
std::mutex g_mutex;
bool g_quiet = false, g_console = false;
int64_t g_start = 0, g_frequency = 1;

int64_t ticks() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

std::string g_last[8]; // the last lines, for the report of a crash
int g_lines = 0;

void write(const char* kind, const char* text) {
    double seconds = double(ticks() - g_start) / double(g_frequency);
    char head[64];
    int n = snprintf(head, sizeof head, "[%8.2f] %s", seconds, kind);
    std::string line(head, size_t(n));
    line += text;
    line += "\r\n";
    std::lock_guard lock(g_mutex);
    g_last[g_lines++ % 8] = line;
    if (g_file != INVALID_HANDLE_VALUE) {
        DWORD done = 0;
        WriteFile(g_file, line.data(), DWORD(line.size()), &done, nullptr);
    }
    if (g_console) {
        fputs(line.c_str(), stdout);
        fflush(stdout);
    }
    OutputDebugStringW(widen(line).c_str());
}

std::string vformat(const char* f, va_list args) {
    va_list copy;
    va_copy(copy, args);
    int n = vsnprintf(nullptr, 0, f, copy);
    va_end(copy);
    std::string s(size_t(std::max(n, 0)), '\0');
    vsnprintf(s.data(), s.size() + 1, f, args);
    return s;
}

void show(const std::string& text) {
    if (!g_quiet) MessageBoxW(nullptr, widen(text).c_str(), L"Greece Car Simulator", MB_OK | MB_ICONERROR | MB_SETFOREGROUND | MB_TOPMOST);
}

void toClipboard(const std::string& text) {
    const std::wstring w = widen(text);
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    if (HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(m), w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(m);
        SetClipboardData(CF_UNICODETEXT, m);
    }
    CloseClipboard();
}

// What a photo of the message has to show: where it happened
LONG WINAPI onCrash(EXCEPTION_POINTERS* info) {
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_EXECUTE_HANDLER;
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"?";
    void* address = info->ExceptionRecord->ExceptionAddress;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, LPCWSTR(address), &module))
        GetModuleFileNameW(module, name, MAX_PATH);
    auto shortName = [](const std::string& f) { return f.substr(f.find_last_of("\\/") + 1); };
    std::string before; // the last thing the game wrote
    if (g_lines) before = g_last[(g_lines - 1) % 8];
    std::string where = format("%s  %08lx  %s + 0x%llx", GAME_VERSION, info->ExceptionRecord->ExceptionCode, shortName(narrow(name)).c_str(), (unsigned long long)(uintptr_t(address) - uintptr_t(module)));
    log::error("CRASH: code %08lx at %s + 0x%llx", info->ExceptionRecord->ExceptionCode, narrow(name).c_str(),
               (unsigned long long)(uintptr_t(address) - uintptr_t(module)));
    if (info->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord->NumberParameters >= 2)
        log::error("  %s at 0x%llx", info->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading", (unsigned long long)info->ExceptionRecord->ExceptionInformation[1]);
    int shown = 0;
#if defined(_M_X64) || defined(__x86_64__)
    // The callers, as offsets into the modules; tools/crash_lines.py turns them into source lines
    CONTEXT context = *info->ContextRecord;
    for (int i = 0; i < 24 && context.Rip; i++) {
        DWORD64 base = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
        HMODULE m = nullptr;
        wchar_t who[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, LPCWSTR(context.Rip), &m))
            GetModuleFileNameW(m, who, MAX_PATH);
        std::string file = shortName(narrow(who));
        log::error("  %2d %s + 0x%llx", i, file.c_str(), (unsigned long long)(context.Rip - uintptr_t(m)));
        if (i && shown < 9) { // in the message: only the numbers inside of the game, the names of the others
            const bool own = file.find("GreeceCar") == 0;
            where += (shown % 3 ? "   " : "\n") + (own ? std::string() : file + " ") + format("%llx", (unsigned long long)(context.Rip - uintptr_t(m)));
            shown++;
        }
        if (!f) {
            if (!context.Rsp) break;
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
            continue;
        }
        void* handler = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, f, &context, &handler, &frame, nullptr);
    }
#endif
    std::string dump = files::saveFolder() + "crash.dmp";
    HANDLE f = CreateFileW(widen(dump).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION e{GetCurrentThreadId(), info, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpNormal, &e, nullptr, nullptr);
        CloseHandle(f);
    }
    while (!before.empty() && (before.back() == '\n' || before.back() == '\r')) before.pop_back();
    log::close();
    std::string whole = files::readText(files::saveFolder() + "log.txt");
    if (whole.size() > 6000) whole = whole.substr(0, 1500) + "\r\n...\r\n" + whole.substr(whole.size() - 4400);
    toClipboard(whole);
    show("Το παιχνίδι σταμάτησε από ένα απρόσμενο σφάλμα.\nΒγάλε φωτογραφία αυτό το παράθυρο ή κάνε επικόλληση (Ctrl+V) στο chat: η αναφορά είναι έτοιμη.\n\n"
         "The game stopped because of an unexpected error.\nTake a picture of this window or paste the report (Ctrl+V).\n\n" + where + "\n\n" + before + "\n\n" + files::saveFolder() + "log.txt");
    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

namespace log {

void open(bool console) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_frequency = f.QuadPart;
    g_start = ticks();
    g_console = console;
    std::string path = files::saveFolder() + "log.txt";
    MoveFileExW(widen(path).c_str(), widen(files::saveFolder() + "log_old.txt").c_str(), MOVEFILE_REPLACE_EXISTING);
    g_file = CreateFileW(widen(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void close() {
    std::lock_guard lock(g_mutex);
    if (g_file != INVALID_HANDLE_VALUE) CloseHandle(g_file);
    g_file = INVALID_HANDLE_VALUE;
}

void info(const char* f, ...) {
    va_list a;
    va_start(a, f);
    write("", vformat(f, a).c_str());
    va_end(a);
}
void warn(const char* f, ...) {
    va_list a;
    va_start(a, f);
    write("WARNING: ", vformat(f, a).c_str());
    va_end(a);
}
void error(const char* f, ...) {
    va_list a;
    va_start(a, f);
    write("ERROR: ", vformat(f, a).c_str());
    va_end(a);
}

} // namespace log

std::string format(const char* f, ...) {
    va_list a;
    va_start(a, f);
    std::string s = vformat(f, a);
    va_end(a);
    return s;
}

void setQuietErrors(bool quiet) { g_quiet = quiet; }

void fatal(const std::string& message) {
    log::error("%s", message.c_str());
    log::close();
    show(message);
    ExitProcess(1);
}

void installCrashHandler() { SetUnhandledExceptionFilter(onCrash); }

} // namespace gcs
