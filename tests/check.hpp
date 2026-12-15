#pragma once

// Minimal test helpers: each test program returns the number of failed checks.

#include <cmath>
#include <filesystem>
#include <print>
#include <random>
#include <source_location>
#include <string>

namespace test {

inline int failures = 0;

inline void check(bool ok, const char* expr,
                  std::source_location where = std::source_location::current()) {
    if (ok) return;
    ++failures;
    std::println(stderr, "{}:{}: check failed: {}", where.file_name(), where.line(), expr);
}

inline void check_near(double actual, double expected, double tolerance, const char* expr,
                       std::source_location where = std::source_location::current()) {
    if (std::abs(actual - expected) <= tolerance) return;
    ++failures;
    std::println(stderr, "{}:{}: {}: got {}, expected {} (±{})", where.file_name(),
                 where.line(), expr, actual, expected, tolerance);
}

// A fresh, empty folder under the system temp directory, removed on destruction.
class TempFolder {
public:
    TempFolder() {
        std::random_device rd;
        path_ = std::filesystem::temp_directory_path() /
                ("particle_vtp_test_" + std::to_string(rd()) + std::to_string(rd()));
        std::filesystem::create_directories(path_);
    }
    ~TempFolder() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }
    TempFolder(const TempFolder&) = delete;
    TempFolder& operator=(const TempFolder&) = delete;

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

}  // namespace test

#define CHECK(expr) ::test::check(static_cast<bool>(expr), #expr)
#define CHECK_NEAR(actual, expected, tol) ::test::check_near((actual), (expected), (tol), #actual)
