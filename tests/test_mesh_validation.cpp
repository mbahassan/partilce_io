// Ticket #14: a bad Mesh or Snapshot time is rejected with an exception that
// names the input, before any file is opened, so a rejected Snapshot leaves
// no file and no .pvd entry behind.

#include <UnstructuredGrid.h>

#include "check.hpp"
#include "vtp_reader.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// A unit cube: one hexahedral Cell, corners in VTK order.
template <typename T>
struct UnitCube {
    std::vector<T> x{0, 1, 1, 0, 0, 1, 1, 0};
    std::vector<T> y{0, 0, 1, 1, 0, 0, 1, 1};
    std::vector<T> z{0, 0, 0, 0, 1, 1, 1, 1};
    std::vector<std::int64_t> connectivity{0, 1, 2, 3, 4, 5, 6, 7};

    Mesh<T> view() const { return {x, y, z, connectivity}; }
};

std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

std::map<std::string, std::string> contents(const fs::path& folder) {
    std::map<std::string, std::string> result;
    for (const auto& entry : fs::directory_iterator(folder))
        result[entry.path().filename().string()] = read_text(entry.path());
    return result;
}

template <typename T>
void rejects_a_bad_mesh_or_time_before_writing() {
    test::TempFolder folder;
    const UnitCube<T> cube;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart);
    writer.writeSnapshot(0.0, cube.view());

    const std::vector<T> seven(7), nine(9);
    const std::vector<std::int64_t> short_cell{0, 1, 2, 3, 4, 5, 6};
    const std::vector<std::int64_t> negative{0, 1, 2, 3, -1, 5, 6, 7};
    const std::vector<std::int64_t> past_end{0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 8};

    struct Case {
        double time;
        Mesh<T> mesh;
        std::string message_contains;
    };
    const std::vector<Case> cases{
        {1.0, {cube.x, seven, cube.z, cube.connectivity}, "8 x, 7 y and 8 z values"},
        {1.0, {cube.x, cube.y, nine, cube.connectivity}, "8 x, 8 y and 9 z values"},
        {1.0, {cube.x, cube.y, cube.z, short_cell}, "connectivity has 7 values, not a multiple of 8"},
        {1.0, {cube.x, cube.y, cube.z, negative}, "connectivity[4] (Cell 0, corner 4) is -1"},
        {1.0, {cube.x, cube.y, cube.z, past_end},
         "connectivity[15] (Cell 1, corner 7) is 8, outside its 8 points"},
        {1.0, {{}, {}, {}, cube.connectivity}, "outside its 0 points"},
        {std::numeric_limits<double>::quiet_NaN(), cube.view(), "Snapshot time nan is not finite"},
        {std::numeric_limits<double>::infinity(), cube.view(), "Snapshot time inf is not finite"},
    };
    for (const auto& bad : cases) {
        const auto before = contents(folder.path());
        std::string message;
        try {
            writer.writeSnapshot(bad.time, bad.mesh);
        } catch (const std::invalid_argument& error) {
            message = error.what();
        }
        CHECK(message.find(bad.message_contains) != std::string::npos);
        CHECK(contents(folder.path()) == before);
    }

    // Nothing was counted: the next good Snapshot takes the next number, and
    // the index lists only the good ones.
    CHECK(writer.writeSnapshot(1.0, cube.view()) == folder.path() / "mesh_000001.vtu");
    CHECK(test::read_pvd(writer.pvdPath()).size() == 2);
}

// The Mesh is checked before the Fields, so a bad Mesh is reported even when
// its Fields are fine for the Cell count it claims.
template <typename T>
void reports_a_bad_mesh_before_its_fields() {
    test::TempFolder folder;
    const UnitCube<T> cube;
    const std::vector<T> one{1}, seven(7);
    const std::vector fields{Field<T>::scalar("Pressure", one)};
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart);

    std::string message;
    try {
        writer.writeSnapshot(0.0, {cube.x, seven, cube.z, cube.connectivity}, fields);
    } catch (const std::invalid_argument& error) {
        message = error.what();
    }
    CHECK(message.find("7 y") != std::string::npos);
    CHECK(fs::is_empty(folder.path()));
}

template <typename T>
void run_all() {
    rejects_a_bad_mesh_or_time_before_writing<T>();
    reports_a_bad_mesh_before_its_fields<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
