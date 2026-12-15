//
// Created by mbahassan on 12/15/26.
//

#ifndef WRITEPARTICLE_H
#define WRITEPARTICLE_H

// Writes the state of simulated Particles to VTK PolyData (.vtp) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <quaternion.h>

// How the numbers are stored in a Snapshot file.
enum class Encoding {
    AppendedRaw,  // raw little-endian binary after the XML: small and fast (default)
    Ascii,        // readable text, for debugging
};

// Start mode: begin a new Time Series, replacing any Snapshots with the same
// prefix already in the output folder. There is deliberately no default start
// mode (see docs/adr/0002), and `{}` does not convert to one.
struct FreshStart
{
    explicit FreshStart() = default;
};

inline constexpr FreshStart fresh_start{};

// Start mode: continue an existing Time Series from `restart_time`, keeping
// Snapshots taken at or before it and deleting later ones (docs/adr/0002).
struct Resume
{
    explicit Resume(double time) : restart_time(time) {}
    double restart_time;
};

// A triangulated surface in a Particle's body frame, with vertices measured
// from the center of mass. `conn` holds three vertex indices per Face.
template <std::floating_point T>
struct ShapeTemplate
{
    std::span<const T> x, y, z;
    std::span<const std::int64_t> conn;
};

// Per-Particle state, one value per Particle in every span.
// Orientation is a quaternion (w, x, y, z) rotating body frame to world frame.
template <std::floating_point T>
struct Particles
{
    std::span<const T> x, y, z;
    std::span<const T> qw, qx, qy, qz;
    std::span<const T> vx, vy, vz;
    std::span<const T> wx, wy, wz;
    std::span<const std::int64_t> shape_index;
    std::span<const T> scale = {};          // optional: empty means every Scale is 1
    std::span<const T> temperature = {};    // optional: empty means not written
    std::span<const T> concentration = {};  // optional: empty means not written
};

namespace detail {

struct Vec3 {
    double x, y, z;
};
//
// struct Quaternion {
//     double w, x, y, z;
// };

// Scales q to unit length, so rounding drift doesn't distort the drawn shape.
// inline Quaternion normalized(Quaternion q) {
//     const double length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
//     return {q.w / length, q.x / length, q.y / length, q.z / length};
// }

// Rotates v by the unit quaternion q: v' = v + 2w(q×v) + 2q×(q×v).
inline Vec3 rotate(Quaternion q, Vec3 v) {
    const Vec3 t{2.0 * (q.y * v.z - q.z * v.y),
                 2.0 * (q.z * v.x - q.x * v.z),
                 2.0 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + (q.y * t.z - q.z * t.y),
            v.y + q.w * t.y + (q.z * t.x - q.x * t.z),
            v.z + q.w * t.z + (q.x * t.y - q.y * t.x)};
}

template <typename V>
constexpr std::string_view vtk_type_name() {
    if constexpr (std::same_as<V, float>) return "Float32";
    else if constexpr (std::same_as<V, double>) return "Float64";
    else if constexpr (std::same_as<V, std::int64_t>) return "Int64";
    else if constexpr (std::same_as<V, std::uint64_t>) return "UInt64";
}

template <typename V>
using UnsignedOfSize = std::conditional_t<sizeof(V) == 4, std::uint32_t, std::uint64_t>;

// Appends the little-endian bytes of `value` to `out`.
template <typename V>
void append_little_endian(std::string& out, V value) {
    auto bits = std::bit_cast<UnsignedOfSize<V>>(value);
    if constexpr (std::endian::native == std::endian::big) bits = std::byteswap(bits);
    char bytes[sizeof(V)];
    std::memcpy(bytes, &bits, sizeof(V));
    out.append(bytes, sizeof(V));
}

// Copies each Particle's values onto its Faces: `owner[f]` is the Particle of
// Face f, and the components are interleaved (e.g. vx, vy, vz per Face).
template <typename V>
std::vector<V> per_face(const std::vector<std::int64_t>& owner,
                        std::initializer_list<std::span<const V>> components) {
    std::vector<V> values;
    values.reserve(owner.size() * components.size());
    for (const std::int64_t p : owner)
        for (const auto& component : components)
            values.push_back(component[static_cast<std::size_t>(p)]);
    return values;
}

// One named DataArray of a Snapshot, before it is encoded.
template <std::floating_point T>
struct DataArray {
    std::string name;  // empty for the Points array
    int components = 1;
    std::variant<std::vector<T>, std::vector<std::int64_t>> values;
};

// Encodes DataArrays into XML elements and, for AppendedRaw, the binary block.
template <std::floating_point T>
class ArrayEncoder {
public:
    explicit ArrayEncoder(Encoding encoding) : encoding_(encoding) {}

    void write(std::string& xml, const DataArray<T>& array) {
        std::visit([&](const auto& values) { write_values(xml, array, values); }, array.values);
    }

    // The <AppendedData> element, or nothing for ASCII.
    std::string appended_section() const {
        if (encoding_ != Encoding::AppendedRaw) return {};
        std::string out = "  <AppendedData encoding=\"raw\">\n   _";
        out += appended_;
        out += "\n  </AppendedData>\n";
        return out;
    }

private:
    template <typename V>
    void write_values(std::string& xml, const DataArray<T>& array, const std::vector<V>& values) {
        auto out = std::back_inserter(xml);
        std::format_to(out, "        <DataArray type=\"{}\"", vtk_type_name<V>());
        if (!array.name.empty()) std::format_to(out, " Name=\"{}\"", array.name);
        if (array.components != 1)
            std::format_to(out, " NumberOfComponents=\"{}\"", array.components);

        if (encoding_ == Encoding::Ascii) {
            xml += " format=\"ascii\">\n         ";
            for (const V v : values) std::format_to(out, " {}", v);
            xml += "\n        </DataArray>\n";
            return;
        }

        std::format_to(out, " format=\"appended\" offset=\"{}\"/>\n", appended_.size());
        append_little_endian(appended_, static_cast<std::uint64_t>(values.size() * sizeof(V)));
        for (const V v : values) append_little_endian(appended_, v);
    }

    Encoding encoding_;
    std::string appended_;
};

// The number of a Snapshot file named `<prefix>_<at least 6 digits>.vtp`, or
// nothing when `name` is not a Snapshot of this prefix's Time Series.
inline std::optional<std::size_t> snapshot_number(std::string_view name, std::string_view prefix) {
    constexpr std::string_view tail = ".vtp";
    if (!name.starts_with(prefix) || !name.ends_with(tail)) return std::nullopt;
    name.remove_prefix(prefix.size());
    name.remove_suffix(tail.size());
    if (!name.starts_with('_')) return std::nullopt;
    name.remove_prefix(1);
    if (name.size() < 6 || !std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
    if (error != std::errc{} || end != name.data() + name.size()) return std::nullopt;
    return number;
}

// The Snapshot files of `prefix` in `folder`, with their numbers.
inline std::vector<std::pair<std::size_t, std::filesystem::path>> snapshot_files(
    const std::filesystem::path& folder, const std::string& prefix) {
    std::vector<std::pair<std::size_t, std::filesystem::path>> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.is_regular_file())
            if (const auto number = snapshot_number(entry.path().filename().string(), prefix))
                files.emplace_back(*number, entry.path());
    return files;
}

inline std::string read_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(std::format("cannot open {}", path.string()));
    return {std::istreambuf_iterator<char>(file), {}};
}

// The value of attribute `name` in the XML start tag `tag`, if present.
inline std::optional<std::string> xml_attribute(std::string_view tag, std::string_view name) {
    const std::string key = std::format(" {}=\"", name);
    const auto start = tag.find(key);
    if (start == std::string_view::npos) return std::nullopt;
    const auto value_start = start + key.size();
    const auto value_end = tag.find('"', value_start);
    if (value_end == std::string_view::npos) return std::nullopt;
    return std::string(tag.substr(value_start, value_end - value_start));
}

// Writes `contents` to a hidden temporary file next to `path`, then renames it
// into place, so `path` never holds a truncated file. On failure the
// temporary file is removed and `path` is left as it was.
inline void write_file(const std::filesystem::path& path, const std::string& contents) {
    const std::filesystem::path temporary =
        path.parent_path() / std::format(".{}.tmp", path.filename().string());
    try {
        {
            std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
            if (!file) throw std::runtime_error(std::format("cannot open {}", temporary.string()));
            file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
            file.close();
            if (!file) throw std::runtime_error(std::format("cannot write {}", temporary.string()));
        }
        std::filesystem::rename(temporary, path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}

// Returns `prefix` if it can name files safely: not empty, and without path
// separators (which would put Snapshots outside the output folder) or XML
// special characters (which would break the `.pvd`). Throws otherwise.
inline std::string checked_prefix(std::string prefix) {
    if (prefix.empty()) throw std::invalid_argument("the file prefix is empty");
    if (prefix.find_first_of("/\\&<>\"'") != std::string::npos)
        throw std::invalid_argument(std::format(
            "the file prefix {:?} contains a path separator or XML special character "
            "(one of / \\ & < > \" '); give subfolders in the output folder instead", prefix));
    return prefix;
}

// Throws std::invalid_argument unless `span` is empty (when `optional`) or has
// exactly `count` values.
template <typename V>
void check_length(std::span<const V> span, std::size_t count, std::string_view name,
                  bool optional = false) {
    if (optional && span.empty()) return;
    if (span.size() != count)
        throw std::invalid_argument(std::format(
            "Particles::{} has {} values, expected {} (one per Particle, from x){}",
            name, span.size(), count, optional ? " or none" : ""));
}

// Checks every input of a Snapshot, so nothing is written for bad input.
template <std::floating_point T>
void validate(std::span<const ShapeTemplate<T>> templates, const Particles<T>& p) {
    for (std::size_t s = 0; s < templates.size(); ++s) {
        const ShapeTemplate<T>& shape = templates[s];
        const std::size_t vertices = shape.x.size();
        if (shape.y.size() != vertices || shape.z.size() != vertices)
            throw std::invalid_argument(std::format(
                "Shape Template {} has {} x, {} y and {} z values; they must match",
                s, vertices, shape.y.size(), shape.z.size()));
        if (shape.conn.size() % 3 != 0)
            throw std::invalid_argument(std::format(
                "Shape Template {} has {} CONN values, not a multiple of 3", s, shape.conn.size()));
        for (std::size_t i = 0; i < shape.conn.size(); ++i)
            if (shape.conn[i] < 0 || static_cast<std::size_t>(shape.conn[i]) >= vertices)
                throw std::invalid_argument(std::format(
                    "Shape Template {} CONN[{}] is {}, outside its {} vertices",
                    s, i, shape.conn[i], vertices));
    }

    const std::size_t n = p.x.size();
    check_length(p.y, n, "y");
    check_length(p.z, n, "z");
    check_length(p.qw, n, "qw");
    check_length(p.qx, n, "qx");
    check_length(p.qy, n, "qy");
    check_length(p.qz, n, "qz");
    check_length(p.vx, n, "vx");
    check_length(p.vy, n, "vy");
    check_length(p.vz, n, "vz");
    check_length(p.wx, n, "wx");
    check_length(p.wy, n, "wy");
    check_length(p.wz, n, "wz");
    check_length(p.shape_index, n, "shape_index");
    check_length(p.scale, n, "scale", true);
    check_length(p.temperature, n, "temperature", true);
    check_length(p.concentration, n, "concentration", true);

    for (std::size_t i = 0; i < n; ++i) {
        if (p.shape_index[i] < 0 || static_cast<std::size_t>(p.shape_index[i]) >= templates.size())
            throw std::invalid_argument(std::format(
                "Particle {} has Shape Index {}, but {} Shape Templates were given",
                i, p.shape_index[i], templates.size()));
        const double norm_squared = double{p.qw[i]} * p.qw[i] + double{p.qx[i]} * p.qx[i] +
                                    double{p.qy[i]} * p.qy[i] + double{p.qz[i]} * p.qz[i];
        if (!(norm_squared > 0) || !std::isfinite(norm_squared))
            throw std::invalid_argument(std::format(
                "Particle {} has Orientation ({}, {}, {}, {}), which cannot be normalized",
                i, p.qw[i], p.qx[i], p.qy[i], p.qz[i]));
    }
}

}  // namespace detail

// Writes the Snapshots of one Time Series: one `<prefix>_<NNNNNN>.vtp` per
// Snapshot, and a `<prefix>.pvd` index rewritten after every Snapshot.
template <std::floating_point T>
class Writer {
public:
    // Fresh Start: creates the output folder if needed and removes this prefix's
    // `.pvd` and Snapshot files from it. Other files are left alone.
    Writer(std::filesystem::path folder, std::string prefix, FreshStart,
           Encoding encoding = Encoding::AppendedRaw)
        : folder_(std::move(folder)),
          prefix_(detail::checked_prefix(std::move(prefix))),
          encoding_(encoding) {
        std::filesystem::create_directories(folder_);
        std::filesystem::remove(pvd_path());
        for (const auto& [number, path] : detail::snapshot_files(folder_, prefix_))
            std::filesystem::remove(path);
    }

    // Resume: creates the output folder if needed, reads this prefix's `.pvd`,
    // keeps Snapshots with time <= restart_time and deletes the rest: every
    // dropped entry's file, plus Snapshot files numbered after the last kept
    // one that the `.pvd` never listed (left by a crash). Numbering continues
    // after the last kept Snapshot. A missing `.pvd` means an empty Time Series.
    // Throws std::invalid_argument for a NaN restart time, before any change.
    Writer(std::filesystem::path folder, std::string prefix, Resume resume,
           Encoding encoding = Encoding::AppendedRaw)
        : folder_(std::move(folder)),
          prefix_(detail::checked_prefix(std::move(prefix))),
          encoding_(encoding) {
        if (std::isnan(resume.restart_time))
            throw std::invalid_argument("the Resume restart time is NaN");
        std::filesystem::create_directories(folder_);
        const bool had_pvd = std::filesystem::exists(pvd_path());
        std::vector<std::size_t> kept;
        std::vector<std::size_t> dropped;
        if (had_pvd) {
            for (Entry& entry : read_pvd_entries()) {
                const auto number = detail::snapshot_number(entry.file, prefix_);
                if (!number) throw std::runtime_error(std::format(
                    "{} lists {}, which is not a Snapshot of prefix {}",
                    pvd_path().string(), entry.file, prefix_));
                if (entry.time <= resume.restart_time) {
                    next_index_ = std::max(next_index_, *number + 1);
                    kept.push_back(*number);
                    entries_.push_back(std::move(entry));
                } else {
                    dropped.push_back(*number);
                }
            }
        }
        // Trim the `.pvd` before deleting anything, so a crash in between can
        // never leave it listing files that are gone.
        if (had_pvd) write_pvd();
        // Dropped entries and everything numbered from next_index_ on belong to
        // the abandoned run.
        for (const auto& [number, path] : detail::snapshot_files(folder_, prefix_))
            if (!std::ranges::contains(kept, number) &&
                (number >= next_index_ || std::ranges::contains(dropped, number)))
                std::filesystem::remove(path);
    }

    // The `.pvd` index of this Time Series.
    [[nodiscard]]
    std::filesystem::path pvd_path() const { return folder_ / (prefix_ + ".pvd"); }

    // Writes one Snapshot and returns the path of the file written.
    // Throws std::invalid_argument for bad input (including a time that is not
    // finite) before any file is touched, leaving the folder and the Time
    // Series exactly as they were. If writing fails, the Snapshot is not
    // counted, so a retry reuses its number.
    std::filesystem::path write_snapshot(double time,
                                         std::span<const ShapeTemplate<T>> templates,
                                         const Particles<T>& particles) {
        if (!std::isfinite(time))
            throw std::invalid_argument(std::format("the Snapshot time {} is not finite", time));
        detail::validate(templates, particles);
        const std::size_t n = particles.x.size();

        std::vector<T> points;
        std::vector<std::int64_t> connectivity;
        std::vector<std::int64_t> offsets;
        std::vector<std::int64_t> particle_ids;
        std::int64_t first_vertex = 0;
        for (std::size_t p = 0; p < n; ++p) {
            const auto& shape = templates[static_cast<std::size_t>(particles.shape_index[p])];
            Quaternion q{particles.qw[p], particles.qx[p], particles.qy[p], particles.qz[p]};
            q.normalize();
            const double scale = particles.scale.empty() ? 1.0 : particles.scale[p];
            for (std::size_t v = 0; v < shape.x.size(); ++v) {
                const detail::Vec3 r = detail::rotate(
                    q, {scale * shape.x[v], scale * shape.y[v], scale * shape.z[v]});
                points.push_back(static_cast<T>(particles.x[p] + r.x));
                points.push_back(static_cast<T>(particles.y[p] + r.y));
                points.push_back(static_cast<T>(particles.z[p] + r.z));
            }
            for (const std::int64_t c : shape.conn) connectivity.push_back(first_vertex + c);
            for (std::size_t f = 0; f < shape.conn.size() / 3; ++f) {
                offsets.push_back((offsets.empty() ? 0 : offsets.back()) + 3);
                particle_ids.push_back(static_cast<std::int64_t>(p));
            }
            first_vertex += static_cast<std::int64_t>(shape.x.size());
        }

        const std::size_t point_count = points.size() / 3;
        const std::size_t face_count = offsets.size();

        detail::ArrayEncoder<T> encoder(encoding_);
        std::string xml;
        std::format_to(std::back_inserter(xml),
                       "<?xml version=\"1.0\"?>\n"
                       "<VTKFile type=\"PolyData\" version=\"1.0\" byte_order=\"LittleEndian\" "
                       "header_type=\"UInt64\">\n"
                       "  <PolyData>\n"
                       "    <Piece NumberOfPoints=\"{}\" NumberOfVerts=\"0\" NumberOfLines=\"0\" "
                       "NumberOfStrips=\"0\" NumberOfPolys=\"{}\">\n",
                       point_count, face_count);
        xml += "      <CellData>\n";
        const std::vector<T> unit_scale(particles.scale.empty() ? n : 0, T{1});
        const std::span<const T> scale =
            particles.scale.empty() ? std::span<const T>(unit_scale) : particles.scale;
        const auto& owner = particle_ids;
        const auto& p = particles;
        encoder.write(xml, {"ShapeIndex", 1, detail::per_face(owner, {p.shape_index})});
        encoder.write(xml, {"Scale", 1, detail::per_face(owner, {scale})});
        encoder.write(xml, {"Position", 3, detail::per_face(owner, {p.x, p.y, p.z})});
        encoder.write(xml, {"Orientation", 4, detail::per_face(owner, {p.qw, p.qx, p.qy, p.qz})});
        encoder.write(xml, {"Velocity", 3, detail::per_face(owner, {p.vx, p.vy, p.vz})});
        encoder.write(xml, {"AngularVelocity", 3, detail::per_face(owner, {p.wx, p.wy, p.wz})});
        if (!p.temperature.empty())
            encoder.write(xml, {"Temperature", 1, detail::per_face(owner, {p.temperature})});
        if (!p.concentration.empty())
            encoder.write(xml, {"Concentration", 1, detail::per_face(owner, {p.concentration})});
        encoder.write(xml, {"ParticleId", 1, std::move(particle_ids)});
        xml += "      </CellData>\n      <Points>\n";
        encoder.write(xml, {"", 3, std::move(points)});
        xml += "      </Points>\n      <Polys>\n";
        encoder.write(xml, {"connectivity", 1, std::move(connectivity)});
        encoder.write(xml, {"offsets", 1, std::move(offsets)});
        xml += "      </Polys>\n    </Piece>\n  </PolyData>\n";
        xml += encoder.appended_section();
        xml += "</VTKFile>\n";

        const std::string name = std::format("{}_{:06}.vtp", prefix_, next_index_);
        detail::write_file(folder_ / name, xml);
        entries_.push_back({time, name});
        try {
            write_pvd();
        } catch (...) {
            entries_.pop_back();
            throw;
        }
        ++next_index_;
        return folder_ / name;
    }

private:
    struct Entry {
        double time{};
        std::string file;  // relative to the output folder
    };

    std::vector<Entry> read_pvd_entries() const {
        const std::string xml = detail::read_file(pvd_path());
        std::vector<Entry> entries;
        for (auto pos = xml.find("<DataSet"); pos != std::string::npos;
             pos = xml.find("<DataSet", pos + 1)) {
            const std::string_view tag =
                std::string_view(xml).substr(pos, xml.find('>', pos) - pos);
            const auto time = detail::xml_attribute(tag, "timestep");
            const auto file = detail::xml_attribute(tag, "file");
            double value = 0;
            if (!time || !file ||
                std::from_chars(time->data(), time->data() + time->size(), value).ec != std::errc{})
                throw std::runtime_error(std::format("cannot read {}", pvd_path().string()));
            entries.push_back({value, *file});
        }
        return entries;
    }

    void write_pvd() const {
        std::string xml =
            "<?xml version=\"1.0\"?>\n"
            "<VTKFile type=\"Collection\" version=\"1.0\" byte_order=\"LittleEndian\" "
            "header_type=\"UInt64\">\n"
            "  <Collection>\n";
        for (const Entry& entry : entries_)
            std::format_to(std::back_inserter(xml),
                           "    <DataSet timestep=\"{}\" group=\"\" part=\"0\" file=\"{}\"/>\n",
                           entry.time, entry.file);
        xml += "  </Collection>\n</VTKFile>\n";
        detail::write_file(pvd_path(), xml);
    }

    std::filesystem::path folder_;
    std::string prefix_;
    Encoding encoding_;
    std::size_t next_index_ = 0;
    std::vector<Entry> entries_;
};


#endif //WRITEPARTICLE_H
