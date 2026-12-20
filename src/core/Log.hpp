#pragma once
// Thread-safe logging to stderr and bzr.log.

#include <sstream>
#include <string>

namespace bzr::log {

enum class Level { Debug, Info, Warn, Error };

void init(const std::string& filePath);  // optional; console-only if never called
void shutdown();
void setMinLevel(Level level);
void write(Level level, const std::string& message);

namespace detail {
template <typename... Args>
std::string concat(Args&&... args) {
    std::ostringstream ss;
    (ss << ... << args);
    return ss.str();
}
}  // namespace detail

template <typename... Args> void debug(Args&&... a) { write(Level::Debug, detail::concat(std::forward<Args>(a)...)); }
template <typename... Args> void info(Args&&... a) { write(Level::Info, detail::concat(std::forward<Args>(a)...)); }
template <typename... Args> void warn(Args&&... a) { write(Level::Warn, detail::concat(std::forward<Args>(a)...)); }
template <typename... Args> void error(Args&&... a) { write(Level::Error, detail::concat(std::forward<Args>(a)...)); }

}  // namespace bzr::log
