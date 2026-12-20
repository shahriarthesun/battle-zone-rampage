#include "core/Log.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <mutex>

namespace bzr::log {

namespace {
std::mutex g_mutex;
std::ofstream g_file;
Level g_minLevel = Level::Info;

const char* levelName(Level l) {
    switch (l) {
        case Level::Debug: return "DEBUG";
        case Level::Info: return "INFO ";
        case Level::Warn: return "WARN ";
        case Level::Error: return "ERROR";
    }
    return "?";
}
}  // namespace

void init(const std::string& filePath) {
    std::lock_guard lock(g_mutex);
    g_file.open(filePath, std::ios::out | std::ios::trunc);
}

void shutdown() {
    std::lock_guard lock(g_mutex);
    if (g_file.is_open()) g_file.close();
}

void setMinLevel(Level level) {
    std::lock_guard lock(g_mutex);
    g_minLevel = level;
}

void write(Level level, const std::string& message) {
    std::lock_guard lock(g_mutex);
    if (level < g_minLevel) return;
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[16];
    std::strftime(stamp, sizeof(stamp), "%H:%M:%S", &tm);
    const std::string line = std::string("[") + stamp + "] " + levelName(level) + " " + message + "\n";
    std::cerr << line;
    if (g_file.is_open()) {
        g_file << line;
        g_file.flush();
    }
}

}  // namespace bzr::log
