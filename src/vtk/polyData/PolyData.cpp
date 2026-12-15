//
// Writes the state of simulated Particles to VTK PolyData (.vtp) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//

#include "PolyData.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

struct Vec3
{
    double x, y, z;
};

struct Quaternion
{
    double w, x, y, z;
};

// Scales q to unit length, so rounding drift doesn't distort the drawn shape.
auto normalized(Quaternion q) -> Quaternion
{
    const double length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return {q.w / length, q.x / length, q.y / length, q.z / length};
}

// Rotates v by the unit quaternion q: v' = v + 2w(q×v) + 2q×(q×v).
auto rotate(Quaternion q, Vec3 v) -> Vec3
{
    const Vec3 t{2.0 * (q.y * v.z - q.z * v.y),
                 2.0 * (q.z * v.x - q.x * v.z),
                 2.0 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + (q.y * t.z - q.z * t.y),
            v.y + q.w * t.y + (q.z * t.x - q.x * t.z),
            v.z + q.w * t.z + (q.x * t.y - q.y * t.x)};
}

template <typename V>
constexpr auto vtkTypeName() -> std::string_view
{
    if constexpr (std::same_as<V, float>) return "Float32";
    else if constexpr (std::same_as<V, double>) return "Float64";
    else if constexpr (std::same_as<V, std::int64_t>) return "Int64";
    else if constexpr (std::same_as<V, std::uint64_t>) return "UInt64";
}

template <typename V>
using UnsignedOfSize = std::conditional_t<sizeof(V) == 4, std::uint32_t, std::uint64_t>;

// Appends the little-endian bytes of `value` to `out`.
template <typename V>
auto appendLittleEndian(std::string& out, V value) -> void
{
    auto bits = std::bit_cast<UnsignedOfSize<V>>(value);
    if constexpr (std::endian::native == std::endian::big) bits = std::byteswap(bits);
    char bytes[sizeof(V)];
    std::memcpy(bytes, &bits, sizeof(V));
    out.append(bytes, sizeof(V));
}

// Copies each Particle's values onto its Faces: `owner[f]` is the Particle of
// Face f, and the components are interleaved (e.g. vx, vy, vz per Face).
template <typename V>
auto perFace(const std::vector<std::int64_t>& owner,
             std::initializer_list<std::span<const V>> components) -> std::vector<V>
{
    std::vector<V> values;
    values.reserve(owner.size() * components.size());
    for (const std::int64_t p : owner)
        for (const auto& component : components)
            values.push_back(component[static_cast<std::size_t>(p)]);
    return values;
}

// One named DataArray of a Snapshot, before it is encoded.
template <std::floating_point T>
struct DataArray
{
    std::string name;  // empty for the Points array
    int components = 1;
    std::variant<std::vector<T>, std::vector<std::int64_t>> values;
};

// Encodes DataArrays into XML elements and, for AppendedRaw, the binary block.
template <std::floating_point T>
class ArrayEncoder
{
public:
    explicit ArrayEncoder(Encoding encoding) : encoding(encoding) {}

    auto write(std::string& xml, const DataArray<T>& array) -> void
    {
        std::visit([&](const auto& values) { writeValues(xml, array, values); }, array.values);
    }

    // The <AppendedData> element, or nothing for ASCII.
    [[nodiscard]]
    auto appendedSection() const -> std::string
    {
        if (encoding != Encoding::AppendedRaw) return {};
        std::string out = "  <AppendedData encoding=\"raw\">\n   _";
        out += appended;
        out += "\n  </AppendedData>\n";
        return out;
    }

private:
    template <typename V>
    auto writeValues(std::string& xml, const DataArray<T>& array, const std::vector<V>& values) -> void
    {
        auto out = std::back_inserter(xml);
        std::format_to(out, "        <DataArray type=\"{}\"", vtkTypeName<V>());
        if (!array.name.empty()) std::format_to(out, " Name=\"{}\"", array.name);
        if (array.components != 1)
            std::format_to(out, " NumberOfComponents=\"{}\"", array.components);

        if (encoding == Encoding::Ascii) {
            xml += " format=\"ascii\">\n         ";
            for (const V v : values) std::format_to(out, " {}", v);
            xml += "\n        </DataArray>\n";
            return;
        }

        std::format_to(out, " format=\"appended\" offset=\"{}\"/>\n", appended.size());
        appendLittleEndian(appended, static_cast<std::uint64_t>(values.size() * sizeof(V)));
        for (const V v : values) appendLittleEndian(appended, v);
    }

    Encoding encoding;
    std::string appended;
};

// The number of a Snapshot file named `<prefix>_<at least 6 digits>.vtp`, or
// nothing when `name` is not a Snapshot of this prefix's Time Series.
auto snapshotNumber(std::string_view name, std::string_view prefix) -> std::optional<std::size_t>
{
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
auto snapshotFiles(const std::filesystem::path& folder, const std::string& prefix)
    -> std::vector<std::pair<std::size_t, std::filesystem::path>>
{
    std::vector<std::pair<std::size_t, std::filesystem::path>> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.is_regular_file())
            if (const auto number = snapshotNumber(entry.path().filename().string(), prefix))
                files.emplace_back(*number, entry.path());
    return files;
}

auto readFile(const std::filesystem::path& path) -> std::string
{
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(std::format("cannot open {}", path.string()));
    return {std::istreambuf_iterator<char>(file), {}};
}

// The value of attribute `name` in the XML start tag `tag`, if present.
auto xmlAttribute(std::string_view tag, std::string_view name) -> std::optional<std::string>
{
    const std::string key = std::format(" {}=\"", name);
    const auto start = tag.find(key);
    if (start == std::string_view::npos) return std::nullopt;
    const auto valueStart = start + key.size();
    const auto valueEnd = tag.find('"', valueStart);
    if (valueEnd == std::string_view::npos) return std::nullopt;
    return std::string(tag.substr(valueStart, valueEnd - valueStart));
}

// Writes `contents` to a hidden temporary file next to `path`, then renames it
// into place, so `path` never holds a truncated file. On failure the
// temporary file is removed and `path` is left as it was.
auto writeFile(const std::filesystem::path& path, const std::string& contents) -> void
{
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
auto checkedPrefix(std::string prefix) -> std::string
{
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
auto checkLength(std::span<const V> span, std::size_t count, std::string_view name,
                 bool optional = false) -> void
{
    if (optional && span.empty()) return;
    if (span.size() != count)
        throw std::invalid_argument(std::format(
            "Particles::{} has {} values, expected {} (one per Particle, from x){}",
            name, span.size(), count, optional ? " or none" : ""));
}

// Checks every input of a Snapshot, so nothing is written for bad input.
template <std::floating_point T>
auto validate(std::span<const ShapeTemplate<T>> templates, const Particles<T>& p) -> void
{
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
    checkLength(p.y, n, "y");
    checkLength(p.z, n, "z");
    checkLength(p.qw, n, "qw");
    checkLength(p.qx, n, "qx");
    checkLength(p.qy, n, "qy");
    checkLength(p.qz, n, "qz");
    checkLength(p.vx, n, "vx");
    checkLength(p.vy, n, "vy");
    checkLength(p.vz, n, "vz");
    checkLength(p.wx, n, "wx");
    checkLength(p.wy, n, "wy");
    checkLength(p.wz, n, "wz");
    checkLength(p.shapeIndex, n, "shapeIndex");
    checkLength(p.scale, n, "scale", true);
    checkLength(p.temperature, n, "temperature", true);
    checkLength(p.concentration, n, "concentration", true);

    for (std::size_t i = 0; i < n; ++i) {
        if (p.shapeIndex[i] < 0 || static_cast<std::size_t>(p.shapeIndex[i]) >= templates.size())
            throw std::invalid_argument(std::format(
                "Particle {} has Shape Index {}, but {} Shape Templates were given",
                i, p.shapeIndex[i], templates.size()));
        const double normSquared = double{p.qw[i]} * p.qw[i] + double{p.qx[i]} * p.qx[i] +
                                   double{p.qy[i]} * p.qy[i] + double{p.qz[i]} * p.qz[i];
        if (!(normSquared > 0) || !std::isfinite(normSquared))
            throw std::invalid_argument(std::format(
                "Particle {} has Orientation ({}, {}, {}, {}), which cannot be normalized",
                i, p.qw[i], p.qx[i], p.qy[i], p.qz[i]));
    }
}

}  // namespace detail
}  // namespace

template <std::floating_point T>
PolyData<T>::PolyData(std::filesystem::path outputFolder, std::string filePrefix, FreshStart,
                      Encoding encoding)
    : folder(std::move(outputFolder)),
      prefix(detail::checkedPrefix(std::move(filePrefix))),
      encoding(encoding)
{
    std::filesystem::create_directories(folder);
    std::filesystem::remove(pvdPath());
    for (const auto& [number, path] : detail::snapshotFiles(folder, prefix))
        std::filesystem::remove(path);
}

template <std::floating_point T>
PolyData<T>::PolyData(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
                      Encoding encoding)
    : folder(std::move(outputFolder)),
      prefix(detail::checkedPrefix(std::move(filePrefix))),
      encoding(encoding)
{
    if (std::isnan(resume.restartTime))
        throw std::invalid_argument("the Resume restart time is NaN");
    std::filesystem::create_directories(folder);
    const bool hadPvd = std::filesystem::exists(pvdPath());
    std::vector<std::size_t> kept;
    std::vector<std::size_t> dropped;
    if (hadPvd) {
        for (Entry& entry : readPvdEntries()) {
            const auto number = detail::snapshotNumber(entry.file, prefix);
            if (!number) throw std::runtime_error(std::format(
                "{} lists {}, which is not a Snapshot of prefix {}",
                pvdPath().string(), entry.file, prefix));
            if (entry.time <= resume.restartTime) {
                nextIndex = std::max(nextIndex, *number + 1);
                kept.push_back(*number);
                entries.push_back(std::move(entry));
            } else {
                dropped.push_back(*number);
            }
        }
    }
    // Trim the `.pvd` before deleting anything, so a crash in between can
    // never leave it listing files that are gone.
    if (hadPvd) writePvd();
    // Dropped entries and everything numbered from nextIndex on belong to the
    // abandoned run.
    for (const auto& [number, path] : detail::snapshotFiles(folder, prefix))
        if (!std::ranges::contains(kept, number) &&
            (number >= nextIndex || std::ranges::contains(dropped, number)))
            std::filesystem::remove(path);
}

template <std::floating_point T>
auto PolyData<T>::pvdPath() const -> std::filesystem::path
{
    return folder / (prefix + ".pvd");
}

template <std::floating_point T>
auto PolyData<T>::writeSnapshot(double time,
                                std::span<const ShapeTemplate<T>> templates,
                                const Particles<T>& particles) -> std::filesystem::path
{
    if (!std::isfinite(time))
        throw std::invalid_argument(std::format("the Snapshot time {} is not finite", time));
    detail::validate(templates, particles);
    const std::size_t n = particles.x.size();

    std::vector<T> points;
    std::vector<std::int64_t> connectivity;
    std::vector<std::int64_t> offsets;
    std::vector<std::int64_t> particleIds;
    std::int64_t firstVertex = 0;
    for (std::size_t p = 0; p < n; ++p) {
        const auto& shape = templates[static_cast<std::size_t>(particles.shapeIndex[p])];
        const detail::Quaternion q = detail::normalized(
            {particles.qw[p], particles.qx[p], particles.qy[p], particles.qz[p]});
        const double scale = particles.scale.empty() ? 1.0 : particles.scale[p];
        for (std::size_t v = 0; v < shape.x.size(); ++v) {
            const detail::Vec3 r = detail::rotate(
                q, {scale * shape.x[v], scale * shape.y[v], scale * shape.z[v]});
            points.push_back(static_cast<T>(particles.x[p] + r.x));
            points.push_back(static_cast<T>(particles.y[p] + r.y));
            points.push_back(static_cast<T>(particles.z[p] + r.z));
        }
        for (const std::int64_t c : shape.conn) connectivity.push_back(firstVertex + c);
        for (std::size_t f = 0; f < shape.conn.size() / 3; ++f) {
            offsets.push_back((offsets.empty() ? 0 : offsets.back()) + 3);
            particleIds.push_back(static_cast<std::int64_t>(p));
        }
        firstVertex += static_cast<std::int64_t>(shape.x.size());
    }

    const std::size_t pointCount = points.size() / 3;
    const std::size_t faceCount = offsets.size();

    detail::ArrayEncoder<T> encoder(encoding);
    std::string xml;
    std::format_to(std::back_inserter(xml),
                   "<?xml version=\"1.0\"?>\n"
                   "<VTKFile type=\"PolyData\" version=\"1.0\" byte_order=\"LittleEndian\" "
                   "header_type=\"UInt64\">\n"
                   "  <PolyData>\n"
                   "    <Piece NumberOfPoints=\"{}\" NumberOfVerts=\"0\" NumberOfLines=\"0\" "
                   "NumberOfStrips=\"0\" NumberOfPolys=\"{}\">\n",
                   pointCount, faceCount);
    xml += "      <CellData>\n";
    const std::vector<T> unitScale(particles.scale.empty() ? n : 0, T{1});
    const std::span<const T> scale =
        particles.scale.empty() ? std::span<const T>(unitScale) : particles.scale;
    const auto& owner = particleIds;
    const auto& p = particles;
    encoder.write(xml, {"ShapeIndex", 1, detail::perFace(owner, {p.shapeIndex})});
    encoder.write(xml, {"Scale", 1, detail::perFace(owner, {scale})});
    encoder.write(xml, {"Position", 3, detail::perFace(owner, {p.x, p.y, p.z})});
    encoder.write(xml, {"Orientation", 4, detail::perFace(owner, {p.qw, p.qx, p.qy, p.qz})});
    encoder.write(xml, {"Velocity", 3, detail::perFace(owner, {p.vx, p.vy, p.vz})});
    encoder.write(xml, {"AngularVelocity", 3, detail::perFace(owner, {p.wx, p.wy, p.wz})});
    if (!p.temperature.empty())
        encoder.write(xml, {"Temperature", 1, detail::perFace(owner, {p.temperature})});
    if (!p.concentration.empty())
        encoder.write(xml, {"Concentration", 1, detail::perFace(owner, {p.concentration})});
    encoder.write(xml, {"ParticleId", 1, std::move(particleIds)});
    xml += "      </CellData>\n      <Points>\n";
    encoder.write(xml, {"", 3, std::move(points)});
    xml += "      </Points>\n      <Polys>\n";
    encoder.write(xml, {"connectivity", 1, std::move(connectivity)});
    encoder.write(xml, {"offsets", 1, std::move(offsets)});
    xml += "      </Polys>\n    </Piece>\n  </PolyData>\n";
    xml += encoder.appendedSection();
    xml += "</VTKFile>\n";

    const std::string name = std::format("{}_{:06}.vtp", prefix, nextIndex);
    detail::writeFile(folder / name, xml);
    entries.push_back({time, name});
    try {
        writePvd();
    } catch (...) {
        entries.pop_back();
        throw;
    }
    ++nextIndex;
    return folder / name;
}

template <std::floating_point T>
auto PolyData<T>::readPvdEntries() const -> std::vector<Entry>
{
    const std::string xml = detail::readFile(pvdPath());
    std::vector<Entry> result;
    for (auto pos = xml.find("<DataSet"); pos != std::string::npos;
         pos = xml.find("<DataSet", pos + 1)) {
        const std::string_view tag =
            std::string_view(xml).substr(pos, xml.find('>', pos) - pos);
        const auto time = detail::xmlAttribute(tag, "timestep");
        const auto file = detail::xmlAttribute(tag, "file");
        double value = 0;
        if (!time || !file ||
            std::from_chars(time->data(), time->data() + time->size(), value).ec != std::errc{})
            throw std::runtime_error(std::format("cannot read {}", pvdPath().string()));
        result.push_back({value, *file});
    }
    return result;
}

template <std::floating_point T>
auto PolyData<T>::writePvd() const -> void
{
    std::string xml =
        "<?xml version=\"1.0\"?>\n"
        "<VTKFile type=\"Collection\" version=\"1.0\" byte_order=\"LittleEndian\" "
        "header_type=\"UInt64\">\n"
        "  <Collection>\n";
    for (const Entry& entry : entries)
        std::format_to(std::back_inserter(xml),
                       "    <DataSet timestep=\"{}\" group=\"\" part=\"0\" file=\"{}\"/>\n",
                       entry.time, entry.file);
    xml += "  </Collection>\n</VTKFile>\n";
    detail::writeFile(pvdPath(), xml);
}

template class PolyData<float>;
template class PolyData<double>;
