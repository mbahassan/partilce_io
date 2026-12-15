// Ticket #11: the index is named per file type (`<prefix>.vtp.pvd`,
// docs/adr/0004). Output written before that, with a `<prefix>.pvd` index,
// still resumes safely, and Snapshots of another file type that share the
// prefix are never touched.

#include <PolyData.h>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

template <typename T>
struct Inputs {
    test::Tetrahedron<T> tetrahedron;
    test::TwoParticles<T> particles;
    std::array<ShapeTemplate<T>, 1> templates{tetrahedron.view()};
};

void write_text(const fs::path& path, const std::string& text) { std::ofstream(path) << text; }

std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

// Every file in `folder` with its contents, to check that nothing changed.
std::map<std::string, std::string> contents(const fs::path& folder) {
    std::map<std::string, std::string> result;
    for (const auto& entry : fs::directory_iterator(folder))
        result[entry.path().filename().string()] = read_text(entry.path());
    return result;
}

// A `.pvd` as the writer wrote it before indexes were named per file type.
std::string old_index(const std::vector<std::pair<double, std::string>>& rows) {
    std::string xml =
        "<?xml version=\"1.0\"?>\n"
        "<VTKFile type=\"Collection\" version=\"1.0\" byte_order=\"LittleEndian\" "
        "header_type=\"UInt64\">\n"
        "  <Collection>\n";
    for (const auto& [time, file] : rows)
        xml += "    <DataSet timestep=\"" + std::to_string(time) + "\" group=\"\" part=\"0\" file=\"" +
               file + "\"/>\n";
    return xml + "  </Collection>\n</VTKFile>\n";
}

// A run written with the old naming: Snapshots at t = 0, 1, 2, 3, indexed by
// `run.pvd`. Written with today's writer, then the index renamed back.
template <typename T>
void write_old_run(const fs::path& folder) {
    const Inputs<T> in;
    PolyData<T> writer(folder, "run", freshStart);
    for (int t = 0; t < 4; ++t) writer.writeSnapshot(t, in.templates, in.particles.view());
    fs::rename(writer.pvdPath(), folder / "run.pvd");
}

std::vector<std::string> files(const std::vector<test::PvdEntry>& entries) {
    std::vector<std::string> result;
    for (const auto& entry : entries) result.push_back(entry.file);
    return result;
}

template <typename T>
void names_the_index_after_the_file_type() {
    test::TempFolder folder;
    const Inputs<T> in;
    PolyData<T> writer(folder.path(), "run", freshStart);
    writer.writeSnapshot(0.0, in.templates, in.particles.view());

    CHECK(writer.pvdPath() == folder.path() / "run.vtp.pvd");
    CHECK(fs::exists(folder.path() / "run.vtp.pvd"));
    CHECK(!fs::exists(folder.path() / "run.pvd"));
}

template <typename T>
void resume_picks_up_an_old_index() {
    test::TempFolder folder;
    const Inputs<T> in;
    write_old_run<T>(folder.path());

    PolyData<T> writer(folder.path(), "run", Resume(1.5));

    // The old index was trimmed, rewritten under the new name, then removed.
    CHECK(!fs::exists(folder.path() / "run.pvd"));
    CHECK((files(test::read_pvd(writer.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp"}));
    CHECK(fs::exists(folder.path() / "run_000001.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000002.vtp"));
    CHECK(!fs::exists(folder.path() / "run_000003.vtp"));

    CHECK(writer.writeSnapshot(2.0, in.templates, in.particles.view()) ==
          folder.path() / "run_000002.vtp");
    CHECK((files(test::read_pvd(writer.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp", "run_000002.vtp"}));
}

template <typename T>
void resume_refuses_an_old_index_listing_another_file_type() {
    test::TempFolder folder;
    write_old_run<T>(folder.path());
    write_text(folder.path() / "run_000000.vtu", "mesh");
    write_text(folder.path() / "run.pvd",
               old_index({{0.0, "run_000000.vtp"}, {0.0, "run_000000.vtu"}, {1.0, "run_000001.vtp"}}));
    const auto before = contents(folder.path());

    bool threw = false;
    try {
        PolyData<T> writer(folder.path(), "run", Resume(0.5));
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(contents(folder.path()) == before);
}

template <typename T>
void resume_prefers_the_new_index_and_leaves_the_old_one_alone() {
    test::TempFolder folder;
    const Inputs<T> in;
    {
        PolyData<T> writer(folder.path(), "run", freshStart);
        for (int t = 0; t < 3; ++t) writer.writeSnapshot(t, in.templates, in.particles.view());
    }
    const std::string old = old_index({{0.0, "run_000000.vtp"}});
    write_text(folder.path() / "run.pvd", old);

    PolyData<T> writer(folder.path(), "run", Resume(1.5));

    CHECK((files(test::read_pvd(writer.pvdPath())) ==
           std::vector<std::string>{"run_000000.vtp", "run_000001.vtp"}));
    CHECK(read_text(folder.path() / "run.pvd") == old);
}

template <typename T>
void fresh_start_removes_an_old_index_of_its_own_file_type() {
    test::TempFolder folder;
    write_old_run<T>(folder.path());

    PolyData<T> writer(folder.path(), "run", freshStart);

    CHECK(!fs::exists(folder.path() / "run.pvd"));
    for (const char* gone : {"run_000000.vtp", "run_000001.vtp", "run_000002.vtp", "run_000003.vtp"})
        CHECK(!fs::exists(folder.path() / gone));
}

template <typename T>
void fresh_start_leaves_other_old_indexes_alone() {
    for (const std::string& old : {old_index({{0.0, "run_000000.vtu"}}), std::string("not xml")}) {
        test::TempFolder folder;
        write_text(folder.path() / "run.pvd", old);

        PolyData<T> writer(folder.path(), "run", freshStart);

        CHECK(read_text(folder.path() / "run.pvd") == old);
    }
}

// Snapshots are recognised by their own extension, so a .vtu Time Series with
// the same prefix survives a .vtp Fresh Start and Resume.
template <typename T>
void leaves_snapshots_of_another_file_type_alone() {
    test::TempFolder folder;
    const Inputs<T> in;
    const std::vector<std::string> mesh{"run_000000.vtu", "run_000001.vtu", "run_000009.vtu",
                                        "run.vtu.pvd"};
    for (const auto& name : mesh) write_text(folder.path() / name, "mesh");

    {
        PolyData<T> writer(folder.path(), "run", freshStart);
        for (int t = 0; t < 3; ++t) writer.writeSnapshot(t, in.templates, in.particles.view());
    }
    PolyData<T> writer(folder.path(), "run", Resume(0.5));

    for (const auto& name : mesh) CHECK(read_text(folder.path() / name) == "mesh");
    CHECK((files(test::read_pvd(writer.pvdPath())) == std::vector<std::string>{"run_000000.vtp"}));
}

template <typename T>
void run_all() {
    names_the_index_after_the_file_type<T>();
    resume_picks_up_an_old_index<T>();
    resume_refuses_an_old_index_listing_another_file_type<T>();
    resume_prefers_the_new_index_and_leaves_the_old_one_alone<T>();
    fresh_start_removes_an_old_index_of_its_own_file_type<T>();
    fresh_start_leaves_other_old_indexes_alone<T>();
    leaves_snapshots_of_another_file_type_alone<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
