// Ticket 02: appended raw binary is the default encoding, ASCII is chosen
// explicitly, and values reach the file in the writer's number type without
// conversion.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <string>
#include <vector>

namespace {

using particle_vtp::Encoding;
using particle_vtp::Writer;

template <typename T>
constexpr const char* float_type = sizeof(T) == 4 ? "Float32" : "Float64";

template <typename T>
test::VtpFile write_snapshot(Writer<T>& writer,
                             const test::TwoParticles<T>& particles) {
    const test::Tetrahedron<T> tetrahedron;
    const std::array templates{tetrahedron.view()};
    return test::read_vtp(writer.write_snapshot(0.0, templates, particles.view()));
}

template <typename T>
void defaults_to_appended_raw_little_endian_with_uint64_headers() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    test::VtpFile vtp = write_snapshot(writer, test::TwoParticles<T>{});

    CHECK(vtp.byte_order == "LittleEndian");
    CHECK(vtp.header_type == "UInt64");
    CHECK(vtp.appended_encoding == "raw");
    CHECK(vtp.points.format == "appended");
    CHECK(vtp.cell_data["ParticleId"].format == "appended");
}

template <typename T>
void writes_ascii_when_chosen() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, Encoding::Ascii);
    test::VtpFile vtp = write_snapshot(writer, test::TwoParticles<T>{});

    CHECK(vtp.appended_encoding.empty());
    CHECK(vtp.points.format == "ascii");
    CHECK(vtp.cell_data["ParticleId"].format == "ascii");
}

template <typename T>
void uses_the_writer_number_type_and_64_bit_integers(Encoding encoding) {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, encoding);
    test::VtpFile vtp = write_snapshot(writer, test::TwoParticles<T>{});

    CHECK(vtp.points.type == std::string(float_type<T>));
    CHECK(vtp.cell_data["ParticleId"].type == "Int64");
}

// A Position that is not exactly representable must survive unchanged: the
// template vertex at the center of mass lands exactly on it.
template <typename T>
void keeps_values_exact(Encoding encoding) {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start, encoding);
    test::TwoParticles<T> particles;
    particles.x[0] = static_cast<T>(0.1);
    particles.y[0] = static_cast<T>(-1.0 / 3.0);
    particles.z[0] = static_cast<T>(1e-7);
    test::VtpFile vtp = write_snapshot(writer, particles);

    CHECK(vtp.points.values.size() >= 3);
    if (vtp.points.values.size() < 3) return;
    CHECK(static_cast<T>(vtp.points.values[0]) == particles.x[0]);
    CHECK(static_cast<T>(vtp.points.values[1]) == particles.y[0]);
    CHECK(static_cast<T>(vtp.points.values[2]) == particles.z[0]);
}

template <typename T>
void run_all() {
    defaults_to_appended_raw_little_endian_with_uint64_headers<T>();
    writes_ascii_when_chosen<T>();
    for (const Encoding encoding : {Encoding::AppendedRaw, Encoding::Ascii}) {
        uses_the_writer_number_type_and_64_bit_integers<T>(encoding);
        keeps_values_exact<T>(encoding);
    }
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
