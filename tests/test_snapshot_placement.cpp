// Ticket 01: one Snapshot, end to end. Particles are placed by Position and
// Orientation, Faces are written as triangle polys, and each Face carries its
// ParticleId. Ticket 02: every check runs for both encodings and number types.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace {

using particle_vtp::Encoding;
using particle_vtp::Writer;

template <typename T>
test::VtpFile write_two_particles(const test::TempFolder& folder, Encoding encoding) {
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, encoding);
    const test::Tetrahedron<T> tetrahedron;
    const test::TwoParticles<T> particles;
    const std::array templates{tetrahedron.view()};
    return test::read_vtp(writer.write_snapshot(0.0, templates, particles.view()));
}

template <typename T>
void writes_points_placed_by_position_and_orientation(Encoding encoding) {
    test::TempFolder folder;
    const test::VtpFile vtp = write_two_particles<T>(folder, encoding);

    CHECK(vtp.point_count == 8);
    CHECK(vtp.points.components == 3);
    CHECK(vtp.points.values.size() == 24);
    if (vtp.points.values.size() != 24) return;

    // Particle 0 is the template as-is; particle 1 maps (x, y, z) to (-y, x, z) then shifts.
    const std::array<double, 24> expected{
        0, 0, 0,     1, 0, 0,     0, 1, 0,     0, 0, 1,
        10, 20, 30,  10, 21, 30,  9, 20, 30,   10, 20, 31,
    };
    for (std::size_t i = 0; i < expected.size(); ++i)
        CHECK_NEAR(vtp.points.values[i], expected[i], test::tolerance<T>);
}

template <typename T>
void writes_faces_as_triangle_polys_per_particle(Encoding encoding) {
    test::TempFolder folder;
    const test::VtpFile vtp = write_two_particles<T>(folder, encoding);

    CHECK(vtp.poly_count == 8);
    const std::vector<std::int64_t> expected_connectivity{
        0, 1, 2, 0, 1, 3, 0, 2, 3, 1, 2, 3,
        4, 5, 6, 4, 5, 7, 4, 6, 7, 5, 6, 7,
    };
    CHECK(vtp.connectivity == expected_connectivity);
    const std::vector<std::int64_t> expected_offsets{3, 6, 9, 12, 15, 18, 21, 24};
    CHECK(vtp.offsets == expected_offsets);
}

template <typename T>
void tags_every_face_with_its_particle_id(Encoding encoding) {
    test::TempFolder folder;
    const test::VtpFile vtp = write_two_particles<T>(folder, encoding);

    const auto found = vtp.cell_data.find("ParticleId");
    CHECK(found != vtp.cell_data.end());
    if (found == vtp.cell_data.end()) return;
    CHECK(found->second.type == "Int64");
    const std::vector<double> expected{0, 0, 0, 0, 1, 1, 1, 1};
    CHECK(found->second.values == expected);
}

template <typename T>
void names_snapshots_with_prefix_and_counter(Encoding encoding) {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start, encoding);
    const test::Tetrahedron<T> tetrahedron;
    const test::TwoParticles<T> particles;
    const std::array templates{tetrahedron.view()};

    const auto first = writer.write_snapshot(0.0, templates, particles.view());
    const auto second = writer.write_snapshot(0.1, templates, particles.view());

    CHECK(first == folder.path() / "run_000000.vtp");
    CHECK(second == folder.path() / "run_000001.vtp");
    CHECK(std::filesystem::exists(first));
    CHECK(std::filesystem::exists(second));
}

template <typename T>
void run_all(Encoding encoding) {
    writes_points_placed_by_position_and_orientation<T>(encoding);
    writes_faces_as_triangle_polys_per_particle<T>(encoding);
    tags_every_face_with_its_particle_id<T>(encoding);
    names_snapshots_with_prefix_and_counter<T>(encoding);
}

}  // namespace

int main() {
    for (const Encoding encoding : {Encoding::AppendedRaw, Encoding::Ascii}) {
        run_all<double>(encoding);
        run_all<float>(encoding);
    }
    return test::failures;
}
