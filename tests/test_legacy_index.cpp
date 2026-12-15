// Through TimeSeries itself: the index is named per file type
// (`<prefix>.<extension>.pvd`, docs/adr/0004). Output written before that,
// with a `<prefix>.pvd` index, still resumes safely, and Snapshots of another
// file type that share the prefix are never touched. Snapshots here are plain
// text.

#include <TimeSeries.h>

#include "check.hpp"
#include "vtp_reader.hpp"

#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

// A `.pvd` as the writer wrote it before indexes were named per file type.
std::string old_index(const std::vector<std::pair<double, std::string>>& rows) {
    std::string xml =
        "<?xml version=\"1.0\"?>\n"
        "<VTKFile type=\"Collection\" version=\"1.0\" byte_order=\"LittleEndian\" "
        "header_type=\"UInt64\">\n"
        "  <Collection>\n";
    for (const auto& [time, file] : rows)
        xml += std::format("    <DataSet timestep=\"{}\" group=\"\" part=\"0\" file=\"{}\"/>\n",
                           time, file);
    return xml + "  </Collection>\n</VTKFile>\n";
}

// A run written with the old naming: Snapshots at t = 0, 1, 2, 3, indexed by
// `run.pvd`. Written with today's TimeSeries, then the index renamed back.
void write_old_run(const fs::path& folder) {
    TimeSeries series(folder, "run", "vtp", freshStart);
    for (int t = 0; t < 4; ++t) series.write(t, "old run");
    fs::rename(series.pvdPath(), folder / "run.pvd");
}

void names_the_index_after_the_file_type() {
    test::TempFolder folder;
    TimeSeries series(folder.path(), "run", "vtp", freshStart);
    series.write(0.0, "snapshot");

    CHECK(series.pvdPath() == folder.path() / "run.vtp.pvd");
    CHECK(fs::exists(folder.path() / "run.vtp.pvd"));
    CHECK(!fs::exists(folder.path() / "run.pvd"));
}

void resume_picks_up_an_old_index() {
    test::TempFolder folder;
    write_old_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));

    // The old index was trimmed, rewritten under the new name, then removed.
    CHECK(!fs::exists(folder.path() / "run.pvd"));
    CHECK((test::pvd_files(test::read_pvd(series.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp"}));
    CHECK(fs::exists(folder.path() / "run_000001.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));

    CHECK(series.write(2.0, "resumed") == folder.path() / "run_000002.vtp");
    CHECK((test::pvd_files(test::read_pvd(series.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp", "run_000002.vtp"}));
}

void resume_refuses_an_old_index_listing_another_file_type() {
    test::TempFolder folder;
    write_old_run(folder.path());
    test::write_text(folder.path() / "run_000000.vtu", "mesh");
    test::write_text(folder.path() / "run.pvd",
                     old_index({{0.0, "run_000000.vtp"}, {0.0, "run_000000.vtu"},
                                {1.0, "run_000001.vtp"}}));
    const auto before = test::contents(folder.path());

    bool threw = false;
    try {
        TimeSeries series(folder.path(), "run", "vtp", Resume(0.5));
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(test::contents(folder.path()) == before);
}

void resume_prefers_the_new_index_and_leaves_the_old_one_alone() {
    test::TempFolder folder;
    {
        TimeSeries series(folder.path(), "run", "vtp", freshStart);
        for (int t = 0; t < 3; ++t) series.write(t, "snapshot");
    }
    const std::string old = old_index({{0.0, "run_000000.vtp"}});
    test::write_text(folder.path() / "run.pvd", old);

    TimeSeries series(folder.path(), "run", "vtp", Resume(1.5));

    CHECK((test::pvd_files(test::read_pvd(series.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp"}));
    CHECK(test::read_text(folder.path() / "run.pvd") == old);
}

void fresh_start_removes_an_old_index_of_its_own_file_type() {
    test::TempFolder folder;
    write_old_run(folder.path());

    TimeSeries series(folder.path(), "run", "vtp", freshStart);

    CHECK(!fs::exists(folder.path() / "run.pvd"));
    for (const char* gone : {"run_000000.vtp", "run_000001.vtp", "run_000002.vtp", "run_000003.vtp"})
        CHECK(!fs::exists(folder.path() / gone));
}

void fresh_start_leaves_other_old_indexes_alone() {
    for (const std::string& old : {old_index({{0.0, "run_000000.vtu"}}), std::string("not xml")}) {
        test::TempFolder folder;
        test::write_text(folder.path() / "run.pvd", old);

        TimeSeries series(folder.path(), "run", "vtp", freshStart);

        CHECK(test::read_text(folder.path() / "run.pvd") == old);
    }
}

// Snapshots are recognised by their own extension, so a .vtu Time Series with
// the same prefix survives a .vtp Fresh Start and Resume, and the other way
// round.
void leaves_snapshots_of_another_file_type_alone() {
    test::TempFolder folder;
    {
        TimeSeries mesh(folder.path(), "run", "vtu", freshStart);
        for (const double t : {0.0, 1.0, 9.0}) mesh.write(t, "mesh");
    }
    const auto mesh_files = test::contents(folder.path());
    {
        TimeSeries particles(folder.path(), "run", "vtp", freshStart);
        for (int t = 0; t < 3; ++t) particles.write(t, "particles");
    }
    TimeSeries particles(folder.path(), "run", "vtp", Resume(0.5));

    for (const auto& [name, text] : mesh_files)
        CHECK(test::read_text(folder.path() / name) == text);
    CHECK((test::pvd_files(test::read_pvd(particles.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp"}));

    TimeSeries mesh(folder.path(), "run", "vtu", freshStart);
    CHECK(fs::exists(folder.path() / "run_000000.vtp"));
    CHECK(fs::exists(particles.pvdPath()));
    CHECK(!fs::exists(folder.path() / "run_000000.vtu"));
}

}  // namespace

int main() {
    names_the_index_after_the_file_type();
    resume_picks_up_an_old_index();
    resume_refuses_an_old_index_listing_another_file_type();
    resume_prefers_the_new_index_and_leaves_the_old_one_alone();
    fresh_start_removes_an_old_index_of_its_own_file_type();
    fresh_start_leaves_other_old_indexes_alone();
    leaves_snapshots_of_another_file_type_alone();
    return test::failures;
}
