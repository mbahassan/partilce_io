// Ticket 04: every Face carries its Particle's full state as cell data;
// Temperature and Concentration are written only when given.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace {

using particle_vtp::Encoding;
using particle_vtp::ShapeTemplate;
using particle_vtp::Writer;

template <typename T>
struct Triangle {
    std::array<T, 3> x{0, 1, 0};
    std::array<T, 3> y{0, 0, 1};
    std::array<T, 3> z{0, 0, 0};
    std::array<std::int64_t, 3> conn{0, 1, 2};

    ShapeTemplate<T> view() const { return {x, y, z, conn}; }
};

// Particle 0 is a tetrahedron (4 Faces), particle 1 a triangle (1 Face),
// and every value differs so a mix-up between particles shows.
template <typename T>
struct DistinctParticles : test::TwoParticles<T> {
    std::vector<T> scale{1.5, 0.25};
    std::vector<T> temperature{300, 450.5};
    std::vector<T> concentration{0.125, 0.75};

    DistinctParticles() {
        this->vx = {1, -1};
        this->vy = {2, -2};
        this->vz = {3, -3};
        this->wx = {0.5, -0.5};
        this->wy = {0.25, -0.25};
        this->wz = {4, -4};
        this->shape_index = {0, 1};
    }
};

// What a Face of each particle should carry, per array, in the file's order.
const std::array face_owner{0, 0, 0, 0, 1};

template <typename T>
test::VtpFile write(Encoding encoding, const particle_vtp::Particles<T>& particles) {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, encoding);
    const test::Tetrahedron<T> tetrahedron;
    const Triangle<T> triangle;
    const std::array templates{tetrahedron.view(), triangle.view()};
    return test::read_vtp(writer.write_snapshot(0.0, templates, particles));
}

// Checks array `name` against the per-particle values, copied once per Face.
void check_array(const test::VtpFile& vtp, const std::string& name, int components,
                 const std::string& type, const std::vector<std::vector<double>>& per_particle,
                 double tolerance) {
    const auto found = vtp.cell_data.find(name);
    CHECK(found != vtp.cell_data.end());
    if (found == vtp.cell_data.end()) return;
    const test::VtpArray& array = found->second;
    CHECK(array.components == components);
    CHECK(array.type == type);
    CHECK(array.values.size() == face_owner.size() * static_cast<std::size_t>(components));
    if (array.values.size() != face_owner.size() * static_cast<std::size_t>(components)) return;
    for (std::size_t f = 0; f < face_owner.size(); ++f)
        for (int c = 0; c < components; ++c)
            CHECK_NEAR(array.values[f * static_cast<std::size_t>(components) + static_cast<std::size_t>(c)],
                       per_particle[static_cast<std::size_t>(face_owner[f])][static_cast<std::size_t>(c)],
                       tolerance);
}

template <typename T>
constexpr const char* float_type = sizeof(T) == 4 ? "Float32" : "Float64";

template <typename T>
void copies_every_particle_value_onto_its_own_faces(Encoding encoding) {
    const DistinctParticles<T> particles;
    auto view = particles.view();
    view.scale = particles.scale;
    view.temperature = particles.temperature;
    view.concentration = particles.concentration;
    const test::VtpFile vtp = write<T>(encoding, view);
    const double tol = test::tolerance<T>;
    const double q = particles.half_sqrt2;

    check_array(vtp, "ParticleId", 1, "Int64", {{0}, {1}}, 0);
    check_array(vtp, "ShapeIndex", 1, "Int64", {{0}, {1}}, 0);
    check_array(vtp, "Scale", 1, float_type<T>, {{1.5}, {0.25}}, tol);
    check_array(vtp, "Position", 3, float_type<T>, {{0, 0, 0}, {10, 20, 30}}, tol);
    check_array(vtp, "Orientation", 4, float_type<T>, {{1, 0, 0, 0}, {q, 0, 0, q}}, tol);
    check_array(vtp, "Velocity", 3, float_type<T>, {{1, 2, 3}, {-1, -2, -3}}, tol);
    check_array(vtp, "AngularVelocity", 3, float_type<T>, {{0.5, 0.25, 4}, {-0.5, -0.25, -4}}, tol);
    check_array(vtp, "Temperature", 1, float_type<T>, {{300}, {450.5}}, tol);
    check_array(vtp, "Concentration", 1, float_type<T>, {{0.125}, {0.75}}, tol);
}

template <typename T>
void writes_scale_as_one_when_not_given(Encoding encoding) {
    const DistinctParticles<T> particles;
    const test::VtpFile vtp = write<T>(encoding, particles.view());
    check_array(vtp, "Scale", 1, float_type<T>, {{1}, {1}}, 0);
}

template <typename T>
void writes_temperature_and_concentration_only_when_given(Encoding encoding) {
    const DistinctParticles<T> particles;

    auto neither = particles.view();
    const test::VtpFile none = write<T>(encoding, neither);
    CHECK(!none.cell_data.contains("Temperature"));
    CHECK(!none.cell_data.contains("Concentration"));

    auto only_t = particles.view();
    only_t.temperature = particles.temperature;
    const test::VtpFile t = write<T>(encoding, only_t);
    CHECK(t.cell_data.contains("Temperature"));
    CHECK(!t.cell_data.contains("Concentration"));

    auto only_c = particles.view();
    only_c.concentration = particles.concentration;
    const test::VtpFile c = write<T>(encoding, only_c);
    CHECK(!c.cell_data.contains("Temperature"));
    check_array(c, "Concentration", 1, float_type<T>, {{0.125}, {0.75}}, test::tolerance<T>);

    auto both = particles.view();
    both.temperature = particles.temperature;
    both.concentration = particles.concentration;
    const test::VtpFile tc = write<T>(encoding, both);
    CHECK(tc.cell_data.contains("Temperature"));
    CHECK(tc.cell_data.contains("Concentration"));
}

template <typename T>
void run_all() {
    for (const Encoding encoding : {Encoding::AppendedRaw, Encoding::Ascii}) {
        copies_every_particle_value_onto_its_own_faces<T>(encoding);
        writes_scale_as_one_when_not_given<T>(encoding);
        writes_temperature_and_concentration_only_when_given<T>(encoding);
    }
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
