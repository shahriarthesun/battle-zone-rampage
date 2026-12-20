#pragma once
// Minimal self-registering test framework (no external dependency).

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace bzrtest {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}

struct Failure {
    std::string message;
};

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

}  // namespace bzrtest

#define BZR_CONCAT2(a, b) a##b
#define BZR_CONCAT(a, b) BZR_CONCAT2(a, b)
#define TEST_CASE(name)                                                                      \
    static void BZR_CONCAT(bzr_test_fn_, __LINE__)();                                         \
    static bzrtest::Registrar BZR_CONCAT(bzr_test_reg_, __LINE__)(name, &BZR_CONCAT(bzr_test_fn_, __LINE__)); \
    static void BZR_CONCAT(bzr_test_fn_, __LINE__)()

#define REQUIRE(cond)                                                                        \
    do {                                                                                     \
        if (!(cond)) {                                                                       \
            std::ostringstream bzr_ss;                                                       \
            bzr_ss << __FILE__ << ":" << __LINE__ << ": REQUIRE(" #cond ") failed";         \
            throw bzrtest::Failure{bzr_ss.str()};                                            \
        }                                                                                    \
    } while (0)

#define REQUIRE_MSG(cond, msg)                                                               \
    do {                                                                                     \
        if (!(cond)) {                                                                       \
            std::ostringstream bzr_ss;                                                       \
            bzr_ss << __FILE__ << ":" << __LINE__ << ": REQUIRE(" #cond ") failed: " << msg; \
            throw bzrtest::Failure{bzr_ss.str()};                                            \
        }                                                                                    \
    } while (0)

#define REQUIRE_NEAR(a, b, eps) REQUIRE_MSG(std::fabs((a) - (b)) <= (eps), (a) << " vs " << (b))
