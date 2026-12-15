// Ticket 07: bad input throws before any file is touched, a rejected Snapshot
// changes nothing, and files are written to a temporary name then renamed.

#include <particle_vtp/writer.hpp>

#include "check.hpp"
#include "fixtures.hpp"
#include "vtp_reader.hpp"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using particle_vtp::ShapeTemplate;
using particle_vtp::Writer;

// Every input of one Snapshot, held in vectors so a test can break any of them.
template <typename T>
struct Inputs {
    test::TwoParticles<T> particles;
    std::vector<T> scale{1, 1}, temperature{300, 310}, concentration{0.1, 0.2};
    std::vector<T> tx{0, 1, 0, 0}, ty{0, 0, 1, 0}, tz{0, 0, 0, 1};
    std::vector<std::int64_t> conn{0, 1, 2, 0, 1, 3, 0, 2, 3, 1, 2, 3};

    std::vector<ShapeTemplate<T>> templates() const { return {{tx, ty, tz, conn}}; }
    particle_vtp::Particles<T> view() const {
        auto v = particles.view();
        v.scale = scale;
        v.temperature = temperature;
        v.concentration = concentration;
        return v;
    }
};

// Every file in the folder with its contents, to show nothing changed.
std::map<std::string, std::string> snapshot_of(const fs::path& folder) {
    std::map<std::string, std::string> files;
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.is_directory()) {
            files[entry.path().filename().string()] = "<directory>";
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        files[entry.path().filename().string()] = {std::istreambuf_iterator<char>(in), {}};
    }
    return files;
}

template <typename T>
struct BadCase {
    const char* name;
    std::function<void(Inputs<T>&)> breaks;
};

template <typename T>
std::vector<BadCase<T>> bad_cases() {
    const T nan = std::numeric_limits<T>::quiet_NaN();
    return {
        {"y shorter than x", [](auto& in) { in.particles.y.pop_back(); }},
        {"z longer than x", [](auto& in) { in.particles.z.push_back(0); }},
        {"qw shorter", [](auto& in) { in.particles.qw.pop_back(); }},
        {"qz longer", [](auto& in) { in.particles.qz.push_back(0); }},
        {"vx shorter", [](auto& in) { in.particles.vx.pop_back(); }},
        {"wz shorter", [](auto& in) { in.particles.wz.pop_back(); }},
        {"shape_index shorter", [](auto& in) { in.particles.shape_index.pop_back(); }},
        {"scale wrong length", [](auto& in) { in.scale.push_back(1); }},
        {"temperature wrong length", [](auto& in) { in.temperature.pop_back(); }},
        {"concentration wrong length", [](auto& in) { in.concentration.push_back(0); }},
        {"Shape Index past the templates", [](auto& in) { in.particles.shape_index[1] = 1; }},
        {"negative Shape Index", [](auto& in) { in.particles.shape_index[0] = -1; }},
        {"CONN past the vertices", [](auto& in) { in.conn[5] = 4; }},
        {"negative CONN", [](auto& in) { in.conn[0] = -1; }},
        {"CONN not a multiple of 3", [](auto& in) { in.conn.pop_back(); }},
        {"template y shorter than x", [](auto& in) { in.ty.pop_back(); }},
        {"zero quaternion", [](auto& in) { in.particles.qw[1] = 0; in.particles.qz[1] = 0; }},
        {"NaN quaternion", [nan](auto& in) { in.particles.qx[0] = nan; }},
    };
}

template <typename T>
void rejects_bad_input_and_changes_nothing() {
    for (const BadCase<T>& bad : bad_cases<T>()) {
        test::TempFolder folder;
        Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
        const Inputs<T> good;
        writer.write_snapshot(0.0, good.templates(), good.view());
        const auto before = snapshot_of(folder.path());

        Inputs<T> broken = good;
        bad.breaks(broken);
        bool threw = false;
        try {
            writer.write_snapshot(1.0, broken.templates(), broken.view());
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        if (!threw) std::println(stderr, "no exception for: {}", bad.name);
        CHECK(threw);
        if (snapshot_of(folder.path()) != before)
            std::println(stderr, "folder changed for: {}", bad.name);
        CHECK(snapshot_of(folder.path()) == before);

        // The Time Series carries on as if the rejected call never happened.
        CHECK(writer.write_snapshot(2.0, good.templates(), good.view()) ==
              folder.path() / "run_000001.vtp");
        const auto entries = test::read_pvd(writer.pvd_path());
        CHECK(entries.size() == 2);
        if (entries.size() == 2) CHECK(entries[1].time == 2.0);
    }
}

template <typename T>
void accepts_empty_optional_arrays_and_unused_templates() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
    Inputs<T> in;
    in.scale.clear();
    in.temperature.clear();
    in.concentration.clear();
    auto templates = in.templates();
    templates.push_back(templates.front());  // a second template that no Particle uses

    const auto path = writer.write_snapshot(0.0, templates, in.view());
    CHECK(test::read_vtp(path).point_count == 8);
}

template <typename T>
void leaves_no_temporary_files_behind() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
    const Inputs<T> in;
    for (int i = 0; i < 3; ++i) writer.write_snapshot(i, in.templates(), in.view());

    std::vector<std::string> names;
    for (const auto& [name, contents] : snapshot_of(folder.path())) names.push_back(name);
    CHECK((names == std::vector<std::string>{"run.pvd", "run_000000.vtp", "run_000001.vtp",
                                             "run_000002.vtp"}));
}

// A directory sitting where the next Snapshot file should go makes the final
// rename fail: the writer must throw, clean up its temporary file and not
// count the Snapshot.
template <typename T>
void a_failed_write_leaves_no_partial_file_and_is_not_counted() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
    const Inputs<T> in;
    writer.write_snapshot(0.0, in.templates(), in.view());
    fs::create_directory(folder.path() / "run_000001.vtp");
    fs::create_directory(folder.path() / "run_000001.vtp" / "blocker");
    const auto before = snapshot_of(folder.path());

    bool threw = false;
    try {
        writer.write_snapshot(1.0, in.templates(), in.view());
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(snapshot_of(folder.path()) == before);
    CHECK(test::read_pvd(writer.pvd_path()).size() == 1);

    fs::remove_all(folder.path() / "run_000001.vtp");
    CHECK(writer.write_snapshot(1.0, in.templates(), in.view()) == folder.path() / "run_000001.vtp");
}

// Review finding 2: a Snapshot time that is not finite is rejected.
template <typename T>
void rejects_a_time_that_is_not_finite() {
    for (const double time : {std::numeric_limits<double>::quiet_NaN(),
                              std::numeric_limits<double>::infinity(),
                              -std::numeric_limits<double>::infinity()}) {
        test::TempFolder folder;
        Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
        const Inputs<T> in;
        bool threw = false;
        try {
            writer.write_snapshot(time, in.templates(), in.view());
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
        CHECK(fs::is_empty(folder.path()));
    }
}

// Review finding 5: if the .pvd rewrite fails, the Snapshot is not counted,
// so a retry reuses its number and the .pvd never lists a time twice.
template <typename T>
void a_failed_pvd_rewrite_is_not_counted() {
    test::TempFolder folder;
    Writer<T> writer(folder.path(), "run", particle_vtp::fresh_start);
    const Inputs<T> in;
    writer.write_snapshot(0.0, in.templates(), in.view());
    const fs::path blocker = folder.path() / ".run.pvd.tmp";
    fs::create_directories(blocker / "blocker");

    bool threw = false;
    try {
        writer.write_snapshot(1.0, in.templates(), in.view());
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(test::read_pvd(writer.pvd_path()).size() == 1);

    fs::remove_all(blocker);
    CHECK(writer.write_snapshot(1.0, in.templates(), in.view()) == folder.path() / "run_000001.vtp");
    const auto entries = test::read_pvd(writer.pvd_path());
    CHECK(entries.size() == 2);
    if (entries.size() == 2) CHECK(entries[1].time == 1.0);
}

// Review findings 6 and 7: prefixes that would break the .pvd or escape the
// output folder are rejected by both start modes before anything is touched.
template <typename T>
void rejects_unsafe_prefixes() {
    for (const char* prefix : {"", "sub/run", "sub\\run", "a&b", "a<b", "a>b", "run\"x", "run'x"}) {
        test::TempFolder root;
        const fs::path folder = root.path() / "out";
        int rejected = 0;
        try {
            Writer<T> writer(folder, prefix, particle_vtp::fresh_start);
        } catch (const std::invalid_argument&) {
            ++rejected;
        }
        try {
            Writer<T> writer(folder, prefix, particle_vtp::Resume(0.0));
        } catch (const std::invalid_argument&) {
            ++rejected;
        }
        if (rejected != 2) std::println(stderr, "prefix not rejected: {:?}", prefix);
        CHECK(rejected == 2);
        CHECK(!fs::exists(folder));
    }
}

template <typename T>
void run_all() {
    rejects_a_time_that_is_not_finite<T>();
    a_failed_pvd_rewrite_is_not_counted<T>();
    rejects_unsafe_prefixes<T>();
    rejects_bad_input_and_changes_nothing<T>();
    accepts_empty_optional_arrays_and_unused_templates<T>();
    leaves_no_temporary_files_behind<T>();
    a_failed_write_leaves_no_partial_file_and_is_not_counted<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
