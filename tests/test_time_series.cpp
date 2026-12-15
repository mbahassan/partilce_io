// A Time Series through TimeSeries itself: Snapshot naming, output folder
// creation, a .pvd index rewritten after every Snapshot, Fresh Start as a
// required start mode, checks on the time, prefix and extension, and failed
// writes. Snapshots here are plain text: nothing about what is inside them
// matters to a Time Series.

#include <PolyData.h>
#include <TimeSeries.h>
#include <UnstructuredGrid.h>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <print>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

// The start mode is a required argument, and `{}` must not stand in for it:
// not for a TimeSeries, and not for the writers that hold one.
template <typename W>
concept accepts_braces_as_start_mode = requires { W(fs::path{}, std::string{}, {}); };
template <typename W>
concept accepts_braces_as_start_mode_with_encoding =
    requires { W(fs::path{}, std::string{}, {}, Encoding::Ascii); };
template <typename W>
concept is_a_writer_without_default_start_mode =
    !accepts_braces_as_start_mode<W> && !accepts_braces_as_start_mode_with_encoding<W> &&
    !std::is_constructible_v<W, fs::path, std::string> &&
    !std::is_constructible_v<W, fs::path, std::string, Encoding> &&
    std::is_constructible_v<W, fs::path, std::string, FreshStart> &&
    std::is_constructible_v<W, fs::path, std::string, Resume>;
static_assert(is_a_writer_without_default_start_mode<PolyData<float>>);
static_assert(is_a_writer_without_default_start_mode<PolyData<double>>);
static_assert(is_a_writer_without_default_start_mode<UnstructuredGrid<float>>);
static_assert(is_a_writer_without_default_start_mode<UnstructuredGrid<double>>);

template <typename S>
concept series_accepts_braces_as_start_mode =
    requires { S(fs::path{}, std::string{}, std::string{}, {}); };
static_assert(!series_accepts_braces_as_start_mode<TimeSeries>);
static_assert(!std::is_constructible_v<TimeSeries, fs::path, std::string, std::string>);
static_assert(std::is_constructible_v<TimeSeries, fs::path, std::string, std::string, FreshStart>);
static_assert(std::is_constructible_v<TimeSeries, fs::path, std::string, std::string, Resume>);
static_assert(!std::is_convertible_v<double, Resume>);

void creates_the_output_folder_and_missing_parents() {
    test::TempFolder root;
    const fs::path folder = root.path() / "a" / "b" / "out";
    TimeSeries series(folder, "particles", "vtp", freshStart);
    CHECK(fs::is_directory(folder));
    CHECK(fs::exists(series.write(0.0, "snapshot")));
}

void rewrites_the_pvd_after_every_snapshot() {
    test::TempFolder folder;
    TimeSeries series(folder.path(), "particles", "vtp", freshStart);
    const fs::path pvd = folder.path() / "particles.vtp.pvd";
    CHECK(series.pvdPath() == pvd);
    CHECK(!fs::exists(pvd));

    const fs::path first = series.write(0.0, "first");
    CHECK(first == folder.path() / "particles_000000.vtp");
    CHECK(test::read_text(first) == "first");
    CHECK(test::read_pvd(pvd).size() == 1);

    series.write(0.1, "second");
    series.write(2.5e-3, "third");
    const auto entries = test::read_pvd(pvd);

    // Times are as given (in call order) and files are relative to the folder.
    CHECK((test::pvd_times(entries) == std::vector<double>{0.0, 0.1, 2.5e-3}));
    CHECK((test::pvd_files(entries) == std::vector<std::string>{
               "particles_000000.vtp", "particles_000001.vtp", "particles_000002.vtp"}));
    CHECK(test::read_text(folder.path() / "particles_000002.vtp") == "third");
}

void fresh_start_removes_only_this_prefixs_time_series() {
    test::TempFolder folder;
    const fs::path& dir = folder.path();
    for (const char* name : {"run.vtp.pvd", "run_000000.vtp", "run_000007.vtp", "run_1234567.vtp",
                             "run_notes.txt", "run_abc.vtp", "run_00001.vtp", "run.vtp",
                             "other_000000.vtp", "other.vtp.pvd", "run_x_000000.vtp",
                             "run_000000.vtu", "run.vtu.pvd"})
        test::write_text(dir / name, "old");

    TimeSeries series(dir, "run", "vtp", freshStart);

    for (const char* gone : {"run.vtp.pvd", "run_000000.vtp", "run_000007.vtp", "run_1234567.vtp"})
        CHECK(!fs::exists(dir / gone));
    for (const char* kept : {"run_notes.txt", "run_abc.vtp", "run_00001.vtp", "run.vtp",
                             "other_000000.vtp", "other.vtp.pvd", "run_x_000000.vtp",
                             "run_000000.vtu", "run.vtu.pvd"})
        CHECK(fs::exists(dir / kept));
}

void fresh_start_numbers_from_zero_and_lists_only_new_snapshots() {
    test::TempFolder folder;
    {
        TimeSeries first_run(folder.path(), "run", "vtp", freshStart);
        for (int i = 0; i < 3; ++i) first_run.write(i, "first run");
    }
    TimeSeries second_run(folder.path(), "run", "vtp", freshStart);
    const fs::path written = second_run.write(10.0, "second run");

    CHECK(written == folder.path() / "run_000000.vtp");
    CHECK(!fs::exists(folder.path() / "run_000001.vtp"));
    CHECK((test::pvd_times(test::read_pvd(second_run.pvdPath())) == std::vector<double>{10.0}));
}

void rejects_a_time_that_is_not_finite() {
    for (const double time : {std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity(),
                              -std::numeric_limits<double>::infinity()}) {
        test::TempFolder folder;
        TimeSeries series(folder.path(), "run", "vtp", freshStart);
        bool threw = false;
        try {
            series.write(time, "snapshot");
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
        CHECK(fs::is_empty(folder.path()));
    }
}

// Prefixes that would break the .pvd or escape the output folder, and
// extensions that are not letters and digits, are rejected by both start
// modes before anything is touched.
void rejects_unsafe_prefixes_and_extensions() {
    const std::vector<std::pair<std::string, std::string>> names{
        {"", "vtp"},     {"sub/run", "vtp"}, {"sub\\run", "vtp"}, {"a&b", "vtp"},
        {"a<b", "vtp"},  {"a>b", "vtp"},     {"run\"x", "vtp"},   {"run'x", "vtp"},
        {"run", ""},     {"run", "v.tp"},    {"run", "vt/p"},     {"run", "vt p"},
        {"run", ".vtp"}};
    for (const auto& [prefix, extension] : names) {
        test::TempFolder root;
        const fs::path folder = root.path() / "out";
        int rejected = 0;
        try {
            TimeSeries series(folder, prefix, extension, freshStart);
        } catch (const std::invalid_argument&) {
            ++rejected;
        }
        try {
            TimeSeries series(folder, prefix, extension, Resume(0.0));
        } catch (const std::invalid_argument&) {
            ++rejected;
        }
        if (rejected != 2) std::println(stderr, "not rejected: {:?} {:?}", prefix, extension);
        CHECK(rejected == 2);
        CHECK(!fs::exists(folder));
    }
}

void leaves_no_temporary_files_behind() {
    test::TempFolder folder;
    TimeSeries series(folder.path(), "run", "vtp", freshStart);
    for (int i = 0; i < 3; ++i) series.write(i, "snapshot");

    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(folder.path()))
        names.push_back(entry.path().filename().string());
    std::ranges::sort(names);
    CHECK((names == std::vector<std::string>{"run.vtp.pvd", "run_000000.vtp", "run_000001.vtp",
                                             "run_000002.vtp"}));
}

// True when files can still be created in `folder`, as they can for root
// whatever the permissions say.
bool is_writable(const fs::path& folder) {
    const fs::path probe = folder / "probe";
    std::ofstream(probe) << "x";
    const bool written = fs::exists(probe);
    std::error_code ignored;
    fs::remove(probe, ignored);
    return written;
}

// A Snapshot that can't be written (the output folder is read-only) throws,
// leaves the folder as it was and is not counted.
void a_failed_snapshot_write_is_not_counted() {
    test::TempFolder folder;
    TimeSeries series(folder.path(), "run", "vtp", freshStart);
    series.write(0.0, "first");
    const auto before = test::contents(folder.path());

    fs::permissions(folder.path(), fs::perms::owner_write, fs::perm_options::remove);
    if (is_writable(folder.path())) {
        fs::permissions(folder.path(), fs::perms::owner_write, fs::perm_options::add);
        std::println(stderr, "skipped: a read-only folder is still writable here (root?)");
        return;
    }
    bool threw = false;
    try {
        series.write(1.0, "second");
    } catch (const std::exception&) {
        threw = true;
    }
    fs::permissions(folder.path(), fs::perms::owner_write, fs::perm_options::add);
    CHECK(threw);
    CHECK(test::contents(folder.path()) == before);

    CHECK(series.write(1.0, "second") == folder.path() / "run_000001.vtp");
    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{0.0, 1.0}));
}

// If the index can't be rewritten (a directory stands where it goes), the
// Snapshot is not counted, so a retry reuses its number and the index never
// lists a time twice.
void a_failed_index_write_is_not_counted() {
    test::TempFolder folder;
    TimeSeries series(folder.path(), "run", "vtp", freshStart);
    series.write(0.0, "first");
    fs::remove(series.pvdPath());
    fs::create_directories(series.pvdPath() / "blocker");

    bool threw = false;
    try {
        series.write(1.0, "second");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);

    fs::remove_all(series.pvdPath());
    CHECK(series.write(1.0, "second, again") == folder.path() / "run_000001.vtp");
    CHECK(test::read_text(folder.path() / "run_000001.vtp") == "second, again");
    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{0.0, 1.0}));
}

// The one PolyData test of this file: its Snapshots form a .vtp Time Series.
// (UnstructuredGrid's .vtu counterpart is in test_unstructured_grid.cpp.)
template <typename T>
void particle_snapshots_form_a_vtp_time_series() {
    test::TempFolder folder;
    const test::Tetrahedron<T> tetrahedron;
    const test::TwoParticles<T> particles;
    const std::array<ShapeTemplate<T>, 1> templates{tetrahedron.view()};
    PolyData<T> writer(folder.path(), "particles", freshStart);

    CHECK(writer.writeSnapshot(0.0, templates, particles.view()) ==
          folder.path() / "particles_000000.vtp");
    CHECK(writer.writeSnapshot(0.5, templates, particles.view()) ==
          folder.path() / "particles_000001.vtp");
    CHECK(writer.pvdPath() == folder.path() / "particles.vtp.pvd");
    const auto entries = test::read_pvd(writer.pvdPath());
    CHECK((test::pvd_times(entries) == std::vector<double>{0.0, 0.5}));
    for (const auto& entry : entries)
        CHECK(test::read_vtp(folder.path() / entry.file).point_count == 8);
}

}  // namespace

int main() {
    creates_the_output_folder_and_missing_parents();
    rewrites_the_pvd_after_every_snapshot();
    fresh_start_removes_only_this_prefixs_time_series();
    fresh_start_numbers_from_zero_and_lists_only_new_snapshots();
    rejects_a_time_that_is_not_finite();
    rejects_unsafe_prefixes_and_extensions();
    leaves_no_temporary_files_behind();
    a_failed_snapshot_write_is_not_counted();
    a_failed_index_write_is_not_counted();
    particle_snapshots_form_a_vtp_time_series<double>();
    particle_snapshots_form_a_vtp_time_series<float>();
    return test::failures;
}
