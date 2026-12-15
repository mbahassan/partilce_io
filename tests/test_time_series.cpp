// Ticket 05: Snapshot naming, output folder creation, a .pvd index rewritten
// after every Snapshot, and Fresh Start as a required start mode.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>

namespace {

namespace fs = std::filesystem;
using particle_vtp::Encoding;
using particle_vtp::FreshStart;
using particle_vtp::Writer;

// The start mode is a required argument, and `{}` must not stand in for it.
template <typename W>
concept accepts_braces_as_start_mode = requires { W(fs::path{}, std::string{}, {}); };
template <typename W>
concept accepts_braces_as_start_mode_with_encoding =
    requires { W(fs::path{}, std::string{}, {}, Encoding::Ascii); };
static_assert(!accepts_braces_as_start_mode<Writer<double>>);
static_assert(!accepts_braces_as_start_mode_with_encoding<Writer<double>>);
static_assert(!std::is_constructible_v<Writer<double>, fs::path, std::string>);
static_assert(!std::is_constructible_v<Writer<double>, fs::path, std::string, Encoding>);
static_assert(std::is_constructible_v<Writer<double>, fs::path, std::string, FreshStart>);

template <typename T>
struct Inputs {
    test::Tetrahedron<T> tetrahedron;
    test::TwoParticles<T> particles;
    std::array<particle_vtp::ShapeTemplate<T>, 1> templates{tetrahedron.view()};
};

void touch(const fs::path& path) { std::ofstream(path) << "old"; }

template <typename T>
void creates_the_output_folder_and_missing_parents() {
    test::TempFolder root;
    const fs::path folder = root.path() / "a" / "b" / "out";
    Writer<T> writer(folder, "particles", particle_vtp::fresh_start);
    CHECK(fs::is_directory(folder));

    const Inputs<T> in;
    CHECK(fs::exists(writer.write_snapshot(0.0, in.templates, in.particles.view())));
}

template <typename T>
void rewrites_the_pvd_after_every_snapshot() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "particles", particle_vtp::fresh_start);
    const Inputs<T> in;
    const fs::path pvd = folder.path() / "particles.pvd";
    CHECK(writer.pvd_path() == pvd);

    writer.write_snapshot(0.0, in.templates, in.particles.view());
    std::vector<test::PvdEntry> entries = test::read_pvd(pvd);
    CHECK(entries.size() == 1);

    writer.write_snapshot(0.1, in.templates, in.particles.view());
    writer.write_snapshot(2.5e-3, in.templates, in.particles.view());
    entries = test::read_pvd(pvd);
    CHECK(entries.size() == 3);
    if (entries.size() != 3) return;

    // Times are as given (in call order) and files are relative to the folder.
    CHECK(entries[0].time == 0.0);
    CHECK(entries[1].time == 0.1);
    CHECK(entries[2].time == 2.5e-3);
    CHECK(entries[0].file == "particles_000000.vtp");
    CHECK(entries[1].file == "particles_000001.vtp");
    CHECK(entries[2].file == "particles_000002.vtp");
    for (const auto& entry : entries) CHECK(fs::exists(folder.path() / entry.file));
}

template <typename T>
void fresh_start_removes_only_this_prefixs_time_series() {
    test::TempFolder folder;
    const fs::path& dir = folder.path();
    for (const char* name : {"run.pvd", "run_000000.vtp", "run_000007.vtp", "run_1234567.vtp",
                             "run_notes.txt", "run_abc.vtp", "run_00001.vtp", "run.vtp",
                             "other_000000.vtp", "other.pvd", "run_x_000000.vtp"})
        touch(dir / name);

    Writer<T> writer(dir, "run", particle_vtp::fresh_start);

    for (const char* gone : {"run.pvd", "run_000000.vtp", "run_000007.vtp", "run_1234567.vtp"})
        CHECK(!fs::exists(dir / gone));
    for (const char* kept : {"run_notes.txt", "run_abc.vtp", "run_00001.vtp", "run.vtp",
                             "other_000000.vtp", "other.pvd", "run_x_000000.vtp"})
        CHECK(fs::exists(dir / kept));
}

template <typename T>
void fresh_start_numbers_from_zero_and_lists_only_new_snapshots() {
    test::TempFolder folder;
    const Inputs<T> in;
    {
        Writer<T> first_run(folder.path(), "run", particle_vtp::fresh_start);
        for (int i = 0; i < 3; ++i) first_run.write_snapshot(i, in.templates, in.particles.view());
    }
    Writer<T> second_run(folder.path(), "run", particle_vtp::fresh_start);
    const fs::path written = second_run.write_snapshot(10.0, in.templates, in.particles.view());

    CHECK(written == folder.path() / "run_000000.vtp");
    CHECK(!fs::exists(folder.path() / "run_000001.vtp"));
    const auto entries = test::read_pvd(second_run.pvd_path());
    CHECK(entries.size() == 1);
    if (entries.size() == 1) CHECK(entries[0].time == 10.0);
}

template <typename T>
void run_all() {
    creates_the_output_folder_and_missing_parents<T>();
    rewrites_the_pvd_after_every_snapshot<T>();
    fresh_start_removes_only_this_prefixs_time_series<T>();
    fresh_start_numbers_from_zero_and_lists_only_new_snapshots<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
