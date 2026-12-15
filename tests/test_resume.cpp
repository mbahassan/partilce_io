// Resume, through TimeSeries itself: keeps Snapshots up to the restart time,
// deletes the rest, and continues numbering after the last kept Snapshot
// (docs/adr/0002). Snapshots here are plain text.

#include <TimeSeries.h>

#include "check.hpp"
#include "vtp_reader.hpp"

#include <filesystem>
#include <format>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// A first run that wrote Snapshots at t = 0, 1, 2, 3 (files 000000 to 000003).
void write_first_run(const fs::path& folder) {
    TimeSeries series(folder, "run", "vtp", freshStart);
    for (int t = 0; t < 4; ++t) series.write(t, std::format("first run, t = {}", t));
}

void keeps_snapshots_up_to_the_restart_time_and_deletes_later_ones() {
    test::TempFolder folder;
    write_first_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));

    // The .pvd is trimmed straight away, before any new Snapshot.
    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{0, 1}));
    CHECK(test::read_text(folder.path() / "run_000001.vtp") == "first run, t = 1");
    CHECK(fs::exists(folder.path() / "run_000000.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));
}

void keeps_a_snapshot_taken_exactly_at_the_restart_time() {
    test::TempFolder folder;
    write_first_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", Resume(2.0));

    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{0, 1, 2}));
    CHECK(fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));
}

void continues_numbering_after_the_last_kept_snapshot() {
    test::TempFolder folder;
    write_first_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));
    const fs::path written = series.write(1.75, "resumed");
    series.write(2.25, "resumed again");

    CHECK(written == folder.path() / "run_000002.vtp");
    CHECK(test::read_text(written) == "resumed");
    const auto entries = test::read_pvd(series.pvdPath());
    CHECK((test::pvd_times(entries) == std::vector<double>{0, 1, 1.75, 2.25}));
    CHECK((test::pvd_files(entries) == std::vector<std::string>{"run_000000.vtp", "run_000001.vtp",
                                                            "run_000002.vtp", "run_000003.vtp"}));
}

void deletes_unlisted_snapshot_files_after_the_last_kept_one() {
    test::TempFolder folder;
    write_first_run(folder.path());
    // Written by a run that crashed before its .pvd update.
    test::write_text(folder.path() / "run_000004.vtp", "crashed");

    TimeSeries series(folder.path(), "run", "vtp", Resume(3.0));

    CHECK(!fs::exists(folder.path() / "run_000004.vtp"));
    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{0, 1, 2, 3}));
}

void treats_a_missing_pvd_as_an_empty_time_series() {
    test::TempFolder folder;
    const fs::path out = folder.path() / "new" / "out";

    TimeSeries series(out, "run", "vtp", Resume(5.0));
    CHECK(fs::is_directory(out));
    CHECK(!fs::exists(series.pvdPath()));

    CHECK(series.write(5.5, "first") == out / "run_000000.vtp");
    CHECK((test::pvd_times(test::read_pvd(series.pvdPath())) == std::vector<double>{5.5}));
}

void resuming_before_the_first_snapshot_starts_numbering_from_zero() {
    test::TempFolder folder;
    write_first_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", Resume(-1.0));
    CHECK(test::read_pvd(series.pvdPath()).empty());
    for (int i = 0; i < 4; ++i)
        CHECK(!fs::exists(folder.path() / std::format("run_{:06}.vtp", i)));

    CHECK(series.write(0.0, "again") == folder.path() / "run_000000.vtp");
}

void leaves_files_of_other_time_series_untouched() {
    test::TempFolder folder;
    write_first_run(folder.path());
    const std::vector<std::string> others{"other_000003.vtp", "other.vtp.pvd", "run_notes.txt",
                                          "run_x_000003.vtp", "run_00003.vtp", "run.vtp",
                                          "run_000003.vtu", "run.vtu.pvd"};
    for (const auto& name : others) test::write_text(folder.path() / name, "keep");

    TimeSeries series(folder.path(), "run", "vtp", Resume(0.5));

    for (const auto& name : others) CHECK(test::read_text(folder.path() / name) == "keep");
}

// A NaN restart time must not wipe the Time Series.
void rejects_a_nan_restart_time_without_deleting_anything() {
    test::TempFolder folder;
    write_first_run(folder.path());
    const auto before = test::contents(folder.path());

    bool threw = false;
    try {
        TimeSeries series(folder.path(), "run", "vtp",
                          Resume(std::numeric_limits<double>::quiet_NaN()));
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(test::contents(folder.path()) == before);
}

// When times are not increasing with file number, every dropped entry's file
// is deleted, not just those after the last kept one.
void deletes_dropped_files_even_when_times_are_out_of_order() {
    test::TempFolder folder;
    {
        TimeSeries series(folder.path(), "run", "vtp", freshStart);
        for (const double t : {0.0, 2.0, 1.0}) series.write(t, "snapshot");
    }

    TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));

    CHECK((test::pvd_files(test::read_pvd(series.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000002.vtp"}));
    CHECK(fs::exists(folder.path() / "run_000000.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000001.vtp"));
    CHECK(fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(series.write(1.75, "resumed") == folder.path() / "run_000003.vtp");
}

// The .pvd is trimmed before any file is deleted. The index rewrite is made to
// fail by a directory where its temporary file goes (`.run.vtp.pvd.tmp`,
// documented in TimeSeries.h); Resume must then throw with no Snapshot file
// gone. This is the one fault that hits the rewrite but not the deletions.
void trims_the_pvd_before_deleting_files() {
    test::TempFolder folder;
    write_first_run(folder.path());
    fs::create_directories(folder.path() / ".run.vtp.pvd.tmp" / "blocker");

    bool threw = false;
    try {
        TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
    for (int i = 0; i < 4; ++i) CHECK(fs::exists(folder.path() / std::format("run_{:06}.vtp", i)));
    CHECK(test::read_pvd(folder.path() / "run.vtp.pvd").size() == 4);
}

}  // namespace

int main() {
    rejects_a_nan_restart_time_without_deleting_anything();
    deletes_dropped_files_even_when_times_are_out_of_order();
    trims_the_pvd_before_deleting_files();
    keeps_snapshots_up_to_the_restart_time_and_deletes_later_ones();
    keeps_a_snapshot_taken_exactly_at_the_restart_time();
    continues_numbering_after_the_last_kept_snapshot();
    deletes_unlisted_snapshot_files_after_the_last_kept_one();
    treats_a_missing_pvd_as_an_empty_time_series();
    resuming_before_the_first_snapshot_starts_numbering_from_zero();
    leaves_files_of_other_time_series_untouched();
    return test::failures;
}
