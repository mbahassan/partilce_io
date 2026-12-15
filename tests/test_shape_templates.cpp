// Ticket 03: several Shape Templates picked by Shape Index, templates that change
// between Snapshots, optional Scale, quaternion normalization, empty Snapshots.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace {

using particle_vtp::Encoding;
using particle_vtp::ShapeTemplate;
using particle_vtp::Writer;

// One triangle in the xy plane, distinct from the tetrahedron.
template <typename T>
struct Triangle {
    std::array<T, 3> x{0, 2, 0};
    std::array<T, 3> y{0, 0, 2};
    std::array<T, 3> z{0, 0, 0};
    std::array<std::int64_t, 3> conn{0, 1, 2};

    ShapeTemplate<T> view() const { return {x, y, z, conn}; }
};

template <typename T>
void check_points(const test::VtpFile& vtp, const std::vector<double>& expected) {
    CHECK(vtp.points.values.size() == expected.size());
    if (vtp.points.values.size() != expected.size()) return;
    for (std::size_t i = 0; i < expected.size(); ++i)
        CHECK_NEAR(vtp.points.values[i], expected[i], test::tolerance<T>);
}

template <typename T>
void draws_each_particle_with_the_template_its_shape_index_picks() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const test::Tetrahedron<T> tetrahedron;
    const Triangle<T> triangle;
    const std::array templates{tetrahedron.view(), triangle.view()};
    test::TwoParticles<T> particles;
    particles.shape_index = {1, 0};  // particle 0: triangle, particle 1: tetrahedron

    const test::VtpFile vtp =
        test::read_vtp(writer.write_snapshot(0.0, templates, particles.view()));

    CHECK(vtp.point_count == 3 + 4);
    CHECK(vtp.poly_count == 1 + 4);
    check_points<T>(vtp, {0, 0, 0, 2, 0, 0, 0, 2, 0,
                          10, 20, 30, 10, 21, 30, 9, 20, 30, 10, 20, 31});
    const std::vector<std::int64_t> expected_connectivity{
        0, 1, 2,
        3, 4, 5, 3, 4, 6, 3, 5, 6, 4, 5, 6,
    };
    CHECK(vtp.connectivity == expected_connectivity);
    const std::vector<std::int64_t> expected_offsets{3, 6, 9, 12, 15};
    CHECK(vtp.offsets == expected_offsets);
    const std::vector<double> expected_ids{0, 1, 1, 1, 1};
    CHECK(vtp.cell_data.at("ParticleId").values == expected_ids);
}

template <typename T>
void uses_the_templates_passed_with_each_snapshot() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const test::Tetrahedron<T> tetrahedron;
    const Triangle<T> triangle;
    const test::TwoParticles<T> particles;

    const std::array first_templates{tetrahedron.view()};
    const std::array second_templates{triangle.view()};
    const test::VtpFile first =
        test::read_vtp(writer.write_snapshot(0.0, first_templates, particles.view()));
    const test::VtpFile second =
        test::read_vtp(writer.write_snapshot(0.1, second_templates, particles.view()));

    CHECK(first.point_count == 8);
    CHECK(first.poly_count == 8);
    CHECK(second.point_count == 6);
    CHECK(second.poly_count == 2);
}

template <typename T>
void scales_each_template_by_its_particle_scale() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    const test::TwoParticles<T> particles;
    const std::vector<T> scale{0.5, 2};
    auto view = particles.view();
    view.scale = scale;

    const test::VtpFile vtp = test::read_vtp(writer.write_snapshot(0.0, templates, view));

    // Scale applies before rotation: particle 1's (2, 0, 0) turns to (0, 2, 0).
    check_points<T>(vtp, {0, 0, 0, 0.5, 0, 0, 0, 0.5, 0, 0, 0, 0.5,
                          10, 20, 30, 10, 22, 30, 8, 20, 30, 10, 20, 32});
}

template <typename T>
void treats_a_missing_scale_as_one() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    const test::TwoParticles<T> particles;
    const std::vector<T> ones{1, 1};
    auto with_ones = particles.view();
    with_ones.scale = ones;

    const test::VtpFile without = test::read_vtp(writer.write_snapshot(0.0, templates, particles.view()));
    const test::VtpFile with = test::read_vtp(writer.write_snapshot(0.1, templates, with_ones));

    CHECK(without.points.values == with.points.values);
}

template <typename T>
void normalizes_quaternions_that_are_not_unit_length() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    test::TwoParticles<T> particles;
    for (auto* component : {&particles.qw, &particles.qx, &particles.qy, &particles.qz})
        for (T& value : *component) value *= static_cast<T>(3.7);

    const test::VtpFile vtp =
        test::read_vtp(writer.write_snapshot(0.0, templates, particles.view()));

    check_points<T>(vtp, {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1,
                          10, 20, 30, 10, 21, 30, 9, 20, 30, 10, 20, 31});
}

template <typename T>
void writes_a_valid_empty_snapshot_for_zero_particles(Encoding encoding) {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, encoding);
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    const particle_vtp::Particles<T> none{};

    const test::VtpFile vtp = test::read_vtp(writer.write_snapshot(0.0, templates, none));

    CHECK(vtp.point_count == 0);
    CHECK(vtp.poly_count == 0);
    CHECK(vtp.points.values.empty());
    CHECK(vtp.connectivity.empty());
    CHECK(vtp.offsets.empty());
    CHECK(vtp.cell_data.contains("ParticleId"));
}

template <typename T>
void run_all() {
    draws_each_particle_with_the_template_its_shape_index_picks<T>();
    uses_the_templates_passed_with_each_snapshot<T>();
    scales_each_template_by_its_particle_scale<T>();
    treats_a_missing_scale_as_one<T>();
    normalizes_quaternions_that_are_not_unit_length<T>();
    for (const Encoding encoding : {Encoding::AppendedRaw, Encoding::Ascii})
        writes_a_valid_empty_snapshot_for_zero_particles<T>(encoding);
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
