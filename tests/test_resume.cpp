// Ticket 06: Resume keeps Snapshots up to the restart time, deletes the rest,
// and continues numbering after the last kept Snapshot.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <stdexcept>
#include <limits>
#include <filesystem>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>

namespace {

namespace fs = std::filesystem;
using particle_vtp::Resume;
using particle_vtp::Writer;

// Resume needs a restart time: neither `{}` nor a bare number converts to it.
template <typename W>
concept accepts_braces_as_start_mode = requires { W(fs::path{}, std::string{}, {}); };
static_assert(!accepts_braces_as_start_mode<Writer<double>>);
static_assert(!std::is_convertible_v<double, Resume>);
static_assert(std::is_constructible_v<Writer<double>, fs::path, std::string, Resume>);

template <typename T>
struct Inputs {
    test::Tetrahedron<T> tetrahedron;
    test::TwoParticles<T> particles;
    std::array<particle_vtp::ShapeTemplate<T>, 1> templates{tetrahedron.view()};
};

void touch(const fs::path& path) { std::ofstream(path) << "keep"; }

// A first run that wrote Snapshots at t = 0, 1, 2, 3 (files 000000 to 000003).
template <typename T>
void write_first_run(const fs::path& folder) {
    const Inputs<T> in;
    Writer<T> writer(folder, "run", particle_vtp::fresh_start);
    for (int t = 0; t < 4; ++t) writer.write_snapshot(t, in.templates, in.particles.view());
}

std::vector<double> times(const std::vector<test::PvdEntry>& entries) {
    std::vector<double> result;
    for (const auto& entry : entries) result.push_back(entry.time);
    return result;
}

std::vector<std::string> files(const std::vector<test::PvdEntry>& entries) {
    std::vector<std::string> result;
    for (const auto& entry : entries) result.push_back(entry.file);
    return result;
}

template <typename T>
void keeps_snapshots_up_to_the_restart_time_and_deletes_later_ones() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());

    Writer<T> writer(folder.path(), "run", Resume(1.5));

    // The .pvd is trimmed straight away, before any new Snapshot.
    const auto entries = test::read_pvd(writer.pvd_path());
    CHECK((times(entries) == std::vector<double>{0, 1}));
    CHECK(fs::exists(folder.path() / "run_000000.vtp"));
    CHECK(fs::exists(folder.path() / "run_000001.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));
}

template <typename T>
void keeps_a_snapshot_taken_exactly_at_the_restart_time() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());

    Writer<T> writer(folder.path(), "run", Resume(2.0));

    CHECK((times(test::read_pvd(writer.pvd_path())) == std::vector<double>{0, 1, 2}));
    CHECK(fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));
}

template <typename T>
void continues_numbering_after_the_last_kept_snapshot() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    const Inputs<T> in;

    Writer<T> writer(folder.path(), "run", Resume(1.5));
    const fs::path written = writer.write_snapshot(1.75, in.templates, in.particles.view());
    writer.write_snapshot(2.25, in.templates, in.particles.view());

    CHECK(written == folder.path() / "run_000002.vtp");
    const auto entries = test::read_pvd(writer.pvd_path());
    CHECK((times(entries) == std::vector<double>{0, 1, 1.75, 2.25}));
    CHECK((files(entries) == std::vector<std::string>{"run_000000.vtp", "run_000001.vtp",
                                                      "run_000002.vtp", "run_000003.vtp"}));
    for (const auto& entry : entries) CHECK(test::read_vtp(folder.path() / entry.file).point_count == 8);
}

template <typename T>
void deletes_unlisted_snapshot_files_after_the_last_kept_one() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    touch(folder.path() / "run_000004.vtp");  // written by a run that crashed before its .pvd update

    Writer<T> writer(folder.path(), "run", Resume(3.0));

    CHECK(!fs::exists(folder.path() / "run_000004.vtp"));
    CHECK((times(test::read_pvd(writer.pvd_path())) == std::vector<double>{0, 1, 2, 3}));
}

template <typename T>
void treats_a_missing_pvd_as_an_empty_time_series() {
    test::TempFolder folder;
    const fs::path out = folder.path() / "new" / "out";
    const Inputs<T> in;

    Writer<T> writer(out, "run", Resume(5.0));
    CHECK(fs::is_directory(out));
    CHECK(!fs::exists(writer.pvd_path()));

    const fs::path written = writer.write_snapshot(5.5, in.templates, in.particles.view());
    CHECK(written == out / "run_000000.vtp");
    CHECK((times(test::read_pvd(writer.pvd_path())) == std::vector<double>{5.5}));
}

template <typename T>
void resuming_before_the_first_snapshot_starts_numbering_from_zero() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    const Inputs<T> in;

    Writer<T> writer(folder.path(), "run", Resume(-1.0));
    CHECK(test::read_pvd(writer.pvd_path()).empty());
    for (int i = 0; i < 4; ++i)
        CHECK(!fs::exists(folder.path() / std::format("run_{:06}.vtp", i)));

    CHECK(writer.write_snapshot(0.0, in.templates, in.particles.view()) ==
          folder.path() / "run_000000.vtp");
}

template <typename T>
void leaves_files_of_other_time_series_untouched() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    const std::vector<std::string> others{"other_000003.vtp", "other.pvd", "run_notes.txt",
                                          "run_x_000003.vtp", "run_00003.vtp", "run.vtp"};
    for (const auto& name : others) touch(folder.path() / name);

    Writer<T> writer(folder.path(), "run", Resume(0.5));

    for (const auto& name : others) CHECK(fs::exists(folder.path() / name));
}

// Review finding 1: a NaN restart time must not wipe the Time Series.
template <typename T>
void rejects_a_nan_restart_time_without_deleting_anything() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    const auto pvd_before = test::read_pvd(folder.path() / "run.pvd");

    bool threw = false;
    try {
        Writer<T> writer(folder.path(), "run", Resume(std::numeric_limits<double>::quiet_NaN()));
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    for (int i = 0; i < 4; ++i) CHECK(fs::exists(folder.path() / std::format("run_{:06}.vtp", i)));
    CHECK(test::read_pvd(folder.path() / "run.pvd").size() == pvd_before.size());
}

// Review finding 3: when times are not increasing with file number, every
// dropped entry's file is deleted, not just those after the last kept one.
template <typename T>
void deletes_dropped_files_even_when_times_are_out_of_order() {
    test::TempFolder folder;
    const Inputs<T> in;
    {
        Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
        for (const double t : {0.0, 2.0, 1.0}) writer.write_snapshot(t, in.templates, in.particles.view());
    }

    Writer<T> writer(folder.path(), "run", Resume(1.5));

    CHECK((files(test::read_pvd(writer.pvd_path())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000002.vtp"}));
    CHECK(fs::exists(folder.path() / "run_000000.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000001.vtp"));
    CHECK(fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(writer.write_snapshot(1.75, in.templates, in.particles.view()) ==
          folder.path() / "run_000003.vtp");
}

// Review finding 4: the .pvd is trimmed before any file is deleted. Blocking
// the .pvd rewrite (a directory where its temporary file goes) makes Resume
// fail; no Snapshot file may be gone at that point.
template <typename T>
void trims_the_pvd_before_deleting_files() {
    test::TempFolder folder;
    write_first_run<T>(folder.path());
    fs::create_directories(folder.path() / ".run.pvd.tmp" / "blocker");

    bool threw = false;
    try {
        Writer<T> writer(folder.path(), "run", Resume(1.5));
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
    for (int i = 0; i < 4; ++i) CHECK(fs::exists(folder.path() / std::format("run_{:06}.vtp", i)));
    CHECK(test::read_pvd(folder.path() / "run.pvd").size() == 4);
}

template <typename T>
void run_all() {
    rejects_a_nan_restart_time_without_deleting_anything<T>();
    deletes_dropped_files_even_when_times_are_out_of_order<T>();
    trims_the_pvd_before_deleting_files<T>();
    keeps_snapshots_up_to_the_restart_time_and_deletes_later_ones<T>();
    keeps_a_snapshot_taken_exactly_at_the_restart_time<T>();
    continues_numbering_after_the_last_kept_snapshot<T>();
    deletes_unlisted_snapshot_files_after_the_last_kept_one<T>();
    treats_a_missing_pvd_as_an_empty_time_series<T>();
    resuming_before_the_first_snapshot_starts_numbering_from_zero<T>();
    leaves_files_of_other_time_series_untouched<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
