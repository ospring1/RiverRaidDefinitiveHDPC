// Session log: one file per run in logs/ (riverraid_YYYY-MM-DD_HH-MM-SS.log), for bug reports.
// Captures SDL's own messages, our events, and on Windows a crash report plus a minidump.
// SPDX-License-Identifier: MIT
#pragma once
#include <filesystem>

#ifndef RR_VERSION
#define RR_VERSION "dev"
#endif

namespace rr::logfile {

// Opens a new log in `dir`, keeps the newest `keep` logs, installs the crash handlers.
void init(const std::filesystem::path& dir, int keep = 10);
void shutdown();
// printf-style line, prefixed with the time since start. Thread-safe, flushed at once.
void write(const char* fmt, ...);
const std::filesystem::path& current();

} // namespace rr::logfile

#define RR_LOG(...) ::rr::logfile::write(__VA_ARGS__)
