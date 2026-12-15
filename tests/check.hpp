#pragma once

// Minimal test helpers: each test program returns the number of failed checks.

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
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
                ("io_test_" + std::to_string(rd()) + std::to_string(rd()));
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

inline void write_text(const std::filesystem::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

inline std::string read_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

// Every file in `folder` with its contents, to check that nothing changed.
inline std::map<std::string, std::string> contents(const std::filesystem::path& folder) {
    std::map<std::string, std::string> result;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.is_regular_file()) result[entry.path().filename().string()] = read_text(entry.path());
    return result;
}

}  // namespace test

#define CHECK(expr) ::test::check(static_cast<bool>(expr), #expr)
#define CHECK_NEAR(actual, expected, tol) ::test::check_near((actual), (expected), (tol), #actual)
