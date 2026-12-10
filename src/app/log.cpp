// SPDX-License-Identifier: MIT
#include "log.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <exception>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#endif

namespace rr::logfile {
namespace {
std::FILE* file_ = nullptr;
std::mutex mutex_;
std::filesystem::path path_;
uint64_t start_ = 0;
SDL_LogOutputFunction sdlDefault_ = nullptr;
void* sdlDefaultData_ = nullptr;

void writeRaw(const char* line) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!file_) return;
    const double t = start_ ? double(SDL_GetTicksNS() - start_) / 1e9 : 0.0;
    std::fprintf(file_, "[%9.3f] %s\n", t, line);
    std::fflush(file_);
}

void SDLCALL sdlLog(void* data, int category, SDL_LogPriority prio, const char* msg) {
    static const char* names[] = {"", "TRACE", "VERBOSE", "DEBUG", "INFO", "WARN", "ERROR", "CRITICAL"};
    const char* p = (prio > 0 && prio < int(std::size(names))) ? names[prio] : "LOG";
    char buf[1200];
    std::snprintf(buf, sizeof(buf), "SDL %s: %s", p, msg ? msg : "");
    writeRaw(buf);
    if (sdlDefault_) sdlDefault_(sdlDefaultData_, category, prio, msg);
    (void)data;
}

#ifdef _WIN32
LONG WINAPI onCrash(EXCEPTION_POINTERS* ex) {
    const auto* rec = ex ? ex->ExceptionRecord : nullptr;
    char buf[512];
    HMODULE mod = nullptr;
    char modName[MAX_PATH] = "?";
    const void* addr = rec ? rec->ExceptionAddress : nullptr;
    if (addr && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   static_cast<LPCSTR>(addr), &mod))
        GetModuleFileNameA(mod, modName, MAX_PATH);
    // File name only: the full path would put the user's folder names in a shared report.
    const char* shortName = modName;
    for (const char* c = modName; *c; ++c)
        if (*c == '\\' || *c == '/') shortName = c + 1;
    std::snprintf(buf, sizeof(buf), "CRASH: exception 0x%08lX at %p (%s+0x%llX)", rec ? rec->ExceptionCode : 0ul, addr,
                  shortName, (unsigned long long)(static_cast<const char*>(addr) - reinterpret_cast<const char*>(mod)));
    writeRaw(buf);
    // A minidump next to the log (no memory contents beyond the stacks).
    std::filesystem::path dmp = path_;
    dmp.replace_extension(".dmp");
    HANDLE f = CreateFileW(dmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), ex, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpNormal, ex ? &info : nullptr, nullptr,
                          nullptr);
        CloseHandle(f);
        writeRaw("CRASH: minidump written next to this log (attach both files to the bug report)");
    }
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "River Raid PC",
                             "The game closed with an error.\nA report was saved in the logs folder: "
                             "please attach the .log and .dmp files to the bug report.",
                             nullptr);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

void onTerminate() {
    std::string what = "unknown";
    if (auto e = std::current_exception()) {
        try { std::rethrow_exception(e); }
        catch (const std::exception& x) { what = x.what(); }
        catch (...) {}
    }
    writeRaw(("CRASH: unhandled C++ exception: " + what).c_str());
    std::abort();
}

void prune(const std::filesystem::path& dir, int keep) {
    std::error_code ec;
    std::vector<std::filesystem::path> logs;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        const auto name = e.path().filename().string();
        if (name.rfind("riverraid_", 0) == 0 && e.path().extension() == ".log") logs.push_back(e.path());
    }
    std::sort(logs.begin(), logs.end());  // names sort by date
    for (size_t i = 0; i + size_t(keep) < logs.size(); ++i) {
        std::filesystem::remove(logs[i], ec);
        auto dmp = logs[i];
        std::filesystem::remove(dmp.replace_extension(".dmp"), ec);
    }
}
} // namespace

void init(const std::filesystem::path& dir, int keep) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    prune(dir, keep - 1);
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    char name[64];
    std::strftime(name, sizeof(name), "riverraid_%Y-%m-%d_%H-%M-%S.log", &tm);
    path_ = dir / name;
#ifdef _WIN32
    file_ = _wfopen(path_.c_str(), L"w");
#else
    file_ = std::fopen(path_.c_str(), "w");
#endif
    start_ = SDL_GetTicksNS();
    char stamp[64];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm);
    write("RiverRaidDefinitiveHDPC v%s (built %s) - session started %s", RR_VERSION, __DATE__, stamp);
    SDL_GetLogOutputFunction(&sdlDefault_, &sdlDefaultData_);
    SDL_SetLogOutputFunction(sdlLog, nullptr);
#ifdef _WIN32
    SetUnhandledExceptionFilter(onCrash);
#endif
    std::set_terminate(onTerminate);
}

void shutdown() {
    write("Session ended normally");
    SDL_SetLogOutputFunction(sdlDefault_, sdlDefaultData_);
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_) std::fclose(file_);
    file_ = nullptr;
}

void write(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    writeRaw(buf);
}

const std::filesystem::path& current() { return path_; }

} // namespace rr::logfile
