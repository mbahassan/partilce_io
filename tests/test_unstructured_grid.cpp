// Ticket #12: UnstructuredGrid writes hexahedral Mesh Snapshots as .vtu files
// that form a Time Series indexed by `<prefix>.vtu.pvd`, with Fresh Start and
// Resume, next to a .vtp Time Series of the same prefix without touching it.

#include <PolyData.h>
#include <UnstructuredGrid.h>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

template <typename T>
constexpr const char* float_type = sizeof(T) == 4 ? "Float32" : "Float64";

constexpr std::array encodings{Encoding::AppendedRaw, Encoding::Ascii};

// A unit cube: one hexahedral Cell, corners in VTK order.
template <typename T>
struct UnitCube {
    std::vector<T> x{0, 1, 1, 0, 0, 1, 1, 0};
    std::vector<T> y{0, 0, 1, 1, 0, 0, 1, 1};
    std::vector<T> z{0, 0, 0, 0, 1, 1, 1, 1};
    std::vector<std::int64_t> connectivity{0, 1, 2, 3, 4, 5, 6, 7};

    Mesh<T> view() const { return {x, y, z, connectivity}; }
};

// Two unit cubes side by side along x, sharing the face at x = 1.
// Point (i, j, k) has index i + 3j + 6k for i in 0..2, j and k in 0..1.
template <typename T>
struct TwoCubes {
    std::vector<T> x, y, z;
    std::vector<std::int64_t> connectivity{0, 1, 4, 3, 6, 7, 10, 9,
                                           1, 2, 5, 4, 7, 8, 11, 10};
    TwoCubes() {
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 3; ++i) {
                    x.push_back(static_cast<T>(i));
                    y.push_back(static_cast<T>(j));
                    z.push_back(static_cast<T>(k));
                }
    }

    Mesh<T> view() const { return {x, y, z, connectivity}; }
};

std::vector<double> as_doubles(const std::vector<std::int64_t>& values) {
    return {values.begin(), values.end()};
}

std::vector<std::string> files(const std::vector<test::PvdEntry>& entries) {
    std::vector<std::string> result;
    for (const auto& entry : entries) result.push_back(entry.file);
    return result;
}

template <typename T>
void writes_one_hexahedral_cell(Encoding encoding) {
    test::TempFolder folder;
    const UnitCube<T> cube;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart, encoding);
    const fs::path written = writer.writeSnapshot(0.0, cube.view());
    CHECK(written == folder.path() / "mesh_000000.vtu");

    test::VtpFile vtu = test::read_vtu(written);
    CHECK(vtu.file_type == "UnstructuredGrid");
    CHECK(vtu.byte_order == "LittleEndian");
    CHECK(vtu.header_type == "UInt64");
    CHECK(vtu.point_count == 8);
    CHECK(vtu.cell_count == 1);

    CHECK(vtu.points.type == std::string(float_type<T>));
    CHECK(vtu.points.components == 3);
    std::vector<double> expected;
    for (std::size_t i = 0; i < 8; ++i)
        for (const T v : {cube.x[i], cube.y[i], cube.z[i]}) expected.push_back(v);
    CHECK(vtu.points.values == expected);

    CHECK(vtu.cells["connectivity"].type == "Int64");
    CHECK(vtu.cells["connectivity"].values == as_doubles(cube.connectivity));
    CHECK(vtu.cells["offsets"].type == "Int64");
    CHECK((vtu.cells["offsets"].values == std::vector<double>{8}));
    CHECK(vtu.cells["types"].type == "UInt8");
    CHECK((vtu.cells["types"].values == std::vector<double>{12}));
    CHECK(vtu.cell_data.empty());
    CHECK(vtu.points.format == (encoding == Encoding::Ascii ? "ascii" : "appended"));
}

template <typename T>
void cells_that_share_corners_share_points(Encoding encoding) {
    test::TempFolder folder;
    const TwoCubes<T> cubes;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart, encoding);
    test::VtpFile vtu = test::read_vtu(writer.writeSnapshot(0.0, cubes.view()));

    CHECK(vtu.point_count == 12);
    CHECK(vtu.cell_count == 2);
    CHECK(vtu.points.values.size() == 36);
    CHECK(vtu.cells["connectivity"].values == as_doubles(cubes.connectivity));
    CHECK((vtu.cells["offsets"].values == std::vector<double>{8, 16}));
    CHECK((vtu.cells["types"].values == std::vector<double>{12, 12}));
    // Point 4 is (1, 1, 0), a corner of both Cells.
    CHECK((std::vector<double>(vtu.points.values.begin() + 12, vtu.points.values.begin() + 15) ==
           std::vector<double>{1, 1, 0}));
}

template <typename T>
void writes_a_valid_empty_mesh(Encoding encoding) {
    test::TempFolder folder;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart, encoding);
    test::VtpFile vtu = test::read_vtu(writer.writeSnapshot(0.0, Mesh<T>{}));

    CHECK(vtu.file_type == "UnstructuredGrid");
    CHECK(vtu.point_count == 0);
    CHECK(vtu.cell_count == 0);
    CHECK(vtu.points.values.empty());
    CHECK(vtu.cells["connectivity"].values.empty());
    CHECK(vtu.cells["offsets"].values.empty());
    CHECK(vtu.cells["types"].values.empty());
}

template <typename T>
void forms_a_time_series_indexed_by_the_vtu_pvd() {
    test::TempFolder folder;
    const UnitCube<T> cube;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart);
    for (int t = 0; t < 3; ++t) writer.writeSnapshot(0.5 * t, cube.view());

    CHECK(writer.pvdPath() == folder.path() / "mesh.vtu.pvd");
    const auto entries = test::read_pvd(writer.pvdPath());
    CHECK((files(entries) ==
           std::vector<std::string>{"mesh_000000.vtu", "mesh_000001.vtu", "mesh_000002.vtu"}));
    if (entries.size() == 3) CHECK(entries[2].time == 1.0);
}

template <typename T>
void fresh_start_and_resume_work_for_meshes() {
    test::TempFolder folder;
    const UnitCube<T> cube;
    {
        UnstructuredGrid<T> first(folder.path(), "mesh", freshStart);
        for (int t = 0; t < 4; ++t) first.writeSnapshot(t, cube.view());
    }
    {
        UnstructuredGrid<T> resumed(folder.path(), "mesh", Resume(1.5));
        CHECK(!fs::exists(folder.path() / "mesh_000002.vtu"));
        CHECK(!fs::exists(folder.path() / "mesh_000003.vtu"));
        CHECK(resumed.writeSnapshot(2.0, cube.view()) == folder.path() / "mesh_000002.vtu");
        CHECK((files(test::read_pvd(resumed.pvdPath())) ==
               std::vector<std::string>{"mesh_000000.vtu", "mesh_000001.vtu", "mesh_000002.vtu"}));
    }
    UnstructuredGrid<T> fresh(folder.path(), "mesh", freshStart);
    CHECK(!fs::exists(folder.path() / "mesh_000000.vtu"));
    CHECK(!fs::exists(fresh.pvdPath()));
    CHECK(fresh.writeSnapshot(9.0, cube.view()) == folder.path() / "mesh_000000.vtu");
}

// The scenarios from the ADR-0004 prototype: Particles and a Mesh written into
// one folder with the same prefix keep separate, complete indexes.
template <typename T>
void shares_a_prefix_with_a_particle_time_series() {
    test::TempFolder folder;
    const fs::path& dir = folder.path();
    const UnitCube<T> cube;
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    const test::TwoParticles<T> particles;

    const auto vtp = [&] { return files(test::read_pvd(dir / "run.vtp.pvd")); };
    const auto vtu = [&] { return files(test::read_pvd(dir / "run.vtu.pvd")); };
    const std::vector<std::string> two_vtp{"run_000000.vtp", "run_000001.vtp"};
    const std::vector<std::string> two_vtu{"run_000000.vtu", "run_000001.vtu"};

    // Same prefix, one run.
    {
        PolyData<T> p(dir, "run", freshStart);
        UnstructuredGrid<T> m(dir, "run", freshStart);
        for (int t = 0; t < 2; ++t) {
            p.writeSnapshot(t, templates, particles.view());
            m.writeSnapshot(t, cube.view());
        }
    }
    CHECK(vtp() == two_vtp);
    CHECK(vtu() == two_vtu);

    // Restart from a checkpoint at t = 0.5: both resume.
    {
        PolyData<T> p(dir, "run", Resume(0.5));
        UnstructuredGrid<T> m(dir, "run", Resume(0.5));
        p.writeSnapshot(1.0, templates, particles.view());
        m.writeSnapshot(1.0, cube.view());
    }
    CHECK(vtp() == two_vtp);
    CHECK(vtu() == two_vtu);

    // Rerun only the Particles: the Mesh Time Series stays complete.
    {
        PolyData<T> p(dir, "run", freshStart);
        p.writeSnapshot(0.0, templates, particles.view());
    }
    CHECK((vtp() == std::vector<std::string>{"run_000000.vtp"}));
    CHECK(vtu() == two_vtu);
    for (const auto& file : two_vtu) CHECK(fs::exists(dir / file));
}

template <typename T>
void run_all() {
    for (const Encoding encoding : encodings) {
        writes_one_hexahedral_cell<T>(encoding);
        cells_that_share_corners_share_points<T>(encoding);
        writes_a_valid_empty_mesh<T>(encoding);
    }
    forms_a_time_series_indexed_by_the_vtu_pvd<T>();
    fresh_start_and_resume_work_for_meshes<T>();
    shares_a_prefix_with_a_particle_time_series<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
