#include "TestFramework.hpp"

#include "core/Log.hpp"

#include <chrono>
#include <cstring>

int main(int argc, char** argv) {
    bzr::log::setMinLevel(bzr::log::Level::Warn);
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int passed = 0, failed = 0;
    const auto start = std::chrono::steady_clock::now();
    for (const auto& t : bzrtest::registry()) {
        if (filter && t.name.find(filter) == std::string::npos) continue;
        const auto t0 = std::chrono::steady_clock::now();
        try {
            t.fn();
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::cout << "[PASS] " << t.name << " (" << static_cast<int>(ms) << " ms)\n";
            ++passed;
        } catch (const bzrtest::Failure& f) {
            std::cout << "[FAIL] " << t.name << "\n       " << f.message << "\n";
            ++failed;
        } catch (const std::exception& e) {
            std::cout << "[FAIL] " << t.name << "\n       exception: " << e.what() << "\n";
            ++failed;
        }
    }
    const double total = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << "\n" << passed << " passed, " << failed << " failed (" << total << " s)\n";
    return failed == 0 ? 0 : 1;
}
