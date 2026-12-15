//
// A Time Series: the Snapshot files of one file type from one run, and the
// index that lists them. Domain language: see GLOSSARY.md. Design: see
// docs/adr/.
//

#include "TimeSeries.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <utility>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

// The number of a Snapshot file named `<prefix>_<at least 6 digits>.<extension>`,
// or nothing when `name` is not a Snapshot of this Time Series.
auto snapshotNumber(std::string_view name, std::string_view prefix, std::string_view extension)
    -> std::optional<std::size_t>
{
    if (!name.starts_with(prefix)) return std::nullopt;
    name.remove_prefix(prefix.size());
    if (!name.starts_with('_')) return std::nullopt;
    name.remove_prefix(1);
    if (name.size() <= extension.size() + 1 || !name.ends_with(extension) ||
        name[name.size() - extension.size() - 1] != '.')
        return std::nullopt;
    name.remove_suffix(extension.size() + 1);
    if (name.size() < 6 || !std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
    if (error != std::errc{} || end != name.data() + name.size()) return std::nullopt;
    return number;
}

// The Snapshot files of one Time Series in `folder`, with their numbers.
auto snapshotFiles(const std::filesystem::path& folder, std::string_view prefix,
                   std::string_view extension)
    -> std::vector<std::pair<std::size_t, std::filesystem::path>>
{
    std::vector<std::pair<std::size_t, std::filesystem::path>> files;
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.is_regular_file())
            if (const auto number =
                    snapshotNumber(entry.path().filename().string(), prefix, extension))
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

// The (time, file) rows of a `.pvd` index, in file order.
auto readPvd(const std::filesystem::path& path) -> std::vector<std::pair<double, std::string>>
{
    const std::string xml = readFile(path);
    if (xml.find("<VTKFile type=\"Collection\"") == std::string::npos)
        throw std::runtime_error(std::format("cannot read {}: not a .pvd index", path.string()));
    std::vector<std::pair<double, std::string>> rows;
    for (auto pos = xml.find("<DataSet"); pos != std::string::npos;
         pos = xml.find("<DataSet", pos + 1)) {
        const std::string_view tag =
            std::string_view(xml).substr(pos, xml.find('>', pos) - pos);
        const auto time = xmlAttribute(tag, "timestep");
        const auto file = xmlAttribute(tag, "file");
        double value = 0;
        if (!time || !file ||
            std::from_chars(time->data(), time->data() + time->size(), value).ec != std::errc{})
            throw std::runtime_error(std::format("cannot read {}", path.string()));
        rows.emplace_back(value, *file);
    }
    return rows;
}

// Writes `contents` to a hidden temporary file next to `path`, then renames it
// into place, so `path` never holds a truncated file. On failure the
// temporary file is removed and `path` is left as it was.
auto writeFile(const std::filesystem::path& path, std::string_view contents) -> void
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


// Returns `extension` if it can name files safely: not empty, letters and
// digits only. Throws otherwise.
auto checkedExtension(std::string extension) -> std::string
{
    if (extension.empty() ||
        !std::ranges::all_of(extension, [](unsigned char c) { return std::isalnum(c) != 0; }))
        throw std::invalid_argument(std::format(
            "the file extension {:?} is not letters and digits only", extension));
    return extension;
}

}  // namespace detail
}  // namespace

TimeSeries::TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
                       std::string fileExtension)
    : folder(std::move(outputFolder)),
      prefix(detail::checkedPrefix(std::move(filePrefix))),
      extension(detail::checkedExtension(std::move(fileExtension)))
{
}

TimeSeries::TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
                       std::string fileExtension, FreshStart)
    : TimeSeries(std::move(outputFolder), std::move(filePrefix), std::move(fileExtension))
{
    std::filesystem::create_directories(folder);
    std::filesystem::remove(pvdPath());
    // An old `<prefix>.pvd` goes too, but only when it is this Time Series'
    // index: one that lists anything else, or can't be read, is not ours.
    if (std::filesystem::exists(legacyPvdPath())) {
        bool ours = false;
        try {
            ours = std::ranges::all_of(detail::readPvd(legacyPvdPath()),
                                       [&](const auto& row) { return isOwnSnapshot(row.second); });
        } catch (const std::runtime_error&) {
        }
        if (ours) std::filesystem::remove(legacyPvdPath());
    }
    for (const auto& [number, path] : detail::snapshotFiles(folder, prefix, extension))
        std::filesystem::remove(path);
}

TimeSeries::TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
                       std::string fileExtension, Resume resume)
    : TimeSeries(std::move(outputFolder), std::move(filePrefix), std::move(fileExtension))
{
    if (std::isnan(resume.restartTime))
        throw std::invalid_argument("the Resume restart time is NaN");
    std::filesystem::create_directories(folder);

    // The index: this Time Series' own, or else an old `<prefix>.pvd` written
    // before indexes were named per file type (docs/adr/0004), if it lists
    // only this file type's Snapshots.
    std::vector<std::pair<double, std::string>> rows;
    bool hadIndex = false;
    bool adoptLegacy = false;
    if (std::filesystem::exists(pvdPath())) {
        rows = detail::readPvd(pvdPath());
        hadIndex = true;
    } else if (std::filesystem::exists(legacyPvdPath())) {
        rows = detail::readPvd(legacyPvdPath());
        for (const auto& [time, file] : rows)
            if (!isOwnSnapshot(file))
                throw std::runtime_error(std::format(
                    "{} is an index from before indexes were named per file type, but it lists "
                    "{}, which is not a .{} Snapshot of prefix {}; rename or remove it before "
                    "resuming",
                    legacyPvdPath().string(), file, extension, prefix));
        hadIndex = true;
        adoptLegacy = true;
    }

    std::vector<std::size_t> kept;
    std::vector<std::size_t> dropped;
    for (auto& [time, file] : rows) {
        const auto number = detail::snapshotNumber(file, prefix, extension);
        if (!number) throw std::runtime_error(std::format(
            "{} lists {}, which is not a Snapshot of prefix {}",
            pvdPath().string(), file, prefix));
        if (time <= resume.restartTime) {
            nextIndex = std::max(nextIndex, *number + 1);
            kept.push_back(*number);
            entries.push_back({time, std::move(file)});
        } else {
            dropped.push_back(*number);
        }
    }
    // Trim the index before deleting anything, so a crash in between can never
    // leave it listing files that are gone. An adopted old index is removed
    // only once its replacement is written.
    if (hadIndex) writePvd();
    if (adoptLegacy) std::filesystem::remove(legacyPvdPath());
    // Dropped entries and everything numbered from nextIndex on belong to the
    // abandoned run.
    for (const auto& [number, path] : detail::snapshotFiles(folder, prefix, extension))
        if (!std::ranges::contains(kept, number) &&
            (number >= nextIndex || std::ranges::contains(dropped, number)))
            std::filesystem::remove(path);
}

auto TimeSeries::pvdPath() const -> std::filesystem::path
{
    return folder / std::format("{}.{}.pvd", prefix, extension);
}

auto TimeSeries::legacyPvdPath() const -> std::filesystem::path
{
    return folder / (prefix + ".pvd");
}

auto TimeSeries::isOwnSnapshot(std::string_view file) const -> bool
{
    return detail::snapshotNumber(file, prefix, extension).has_value();
}

auto TimeSeries::write(double time, std::string_view contents) -> std::filesystem::path
{
    if (!std::isfinite(time))
        throw std::invalid_argument(std::format("the Snapshot time {} is not finite", time));

    const std::string name = std::format("{}_{:06}.{}", prefix, nextIndex, extension);
    detail::writeFile(folder / name, contents);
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

auto TimeSeries::writePvd() const -> void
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
