#include "core/Log.h"
#include "core/Files.h"
#include <windows.h>
#include <dbghelp.h>
#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace gcs {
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

void write(const char* kind, const char* text) {
    double seconds = double(ticks() - g_start) / double(g_frequency);
    char head[64];
    int n = snprintf(head, sizeof head, "[%8.2f] %s", seconds, kind);
    std::string line(head, size_t(n));
    line += text;
    line += "\r\n";
    std::lock_guard lock(g_mutex);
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

LONG WINAPI onCrash(EXCEPTION_POINTERS* info) {
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_EXECUTE_HANDLER;
    HMODULE module = nullptr;
    wchar_t name[MAX_PATH] = L"?";
    void* address = info->ExceptionRecord->ExceptionAddress;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, LPCWSTR(address), &module))
        GetModuleFileNameW(module, name, MAX_PATH);
    log::error("CRASH: code %08lx at %s + 0x%llx", info->ExceptionRecord->ExceptionCode, narrow(name).c_str(),
               (unsigned long long)(uintptr_t(address) - uintptr_t(module)));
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
        std::string file = narrow(who);
        log::error("  %2d %s + 0x%llx", i, file.substr(file.find_last_of("\\/") + 1).c_str(), (unsigned long long)(context.Rip - uintptr_t(m)));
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
    log::close();
    show("Το παιχνίδι σταμάτησε από ένα απρόσμενο σφάλμα.\nThe game stopped because of an unexpected error.\n\n" + files::saveFolder() + "log.txt\n" + dump);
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
