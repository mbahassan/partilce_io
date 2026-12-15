//
// The base of every VTK writer: what is not specific to one file type.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//
// VTK<T> owns the Encoding, crash-safe writes and the whole Time Series: the
// numbered Snapshot files `<prefix>_<NNNNNN>.<ext>`, the `<prefix>.<ext>.pvd`
// index (docs/adr/0004) and Fresh Start / Resume (docs/adr/0002). A derived
// writer supplies its VTK file type and extension and builds the <Piece> of
// each Snapshot.
//
// Declarations only, and standard headers only, so that code compiled by nvcc
// can include it (docs/adr/0003). The definitions live in BaseVtk.cpp,
// compiled once for float and double.
//

#ifndef BASEVTK_H
#define BASEVTK_H

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// How the numbers are stored in a Snapshot file.
enum class Encoding
{
    AppendedRaw,  // raw little-endian binary after the XML: small and fast (default)
    Ascii,        // readable text, for debugging
};

// Start mode: begin a new Time Series, replacing any Snapshots with the same
// prefix and file type already in the output folder. There is deliberately no
// default start mode (see docs/adr/0002), and `{}` does not convert to one.
struct FreshStart
{
    explicit FreshStart() = default;
};

inline constexpr FreshStart freshStart{};

// Start mode: continue an existing Time Series from `restartTime`, keeping
// Snapshots taken at or before it and deleting later ones (docs/adr/0002).
struct Resume
{
    explicit Resume(double time) : restartTime(time) {}
    double restartTime;
};

// One named DataArray of a Snapshot, before it is encoded.
template <std::floating_point T>
struct DataArray
{
    std::string name;  // empty for the Points array
    int components = 1;
    std::variant<std::vector<T>, std::vector<std::int64_t>, std::vector<std::uint8_t>> values;
};

// The XML of one Snapshot under construction. A derived writer adds its
// <Piece> to it as text and DataArrays; VTK<T> adds the file around it.
template <std::floating_point T>
class SnapshotXml
{
public:
    explicit SnapshotXml(Encoding encoding);

    // Appends XML text as it is.
    auto text(std::string_view xml) -> void;

    // Appends a <DataArray> element, and for AppendedRaw its values to the
    // binary block that follows the XML.
    auto array(const DataArray<T>& array) -> void;

    [[nodiscard]]
    auto xml() const -> const std::string&;

    // The <AppendedData> element, or nothing for ASCII.
    [[nodiscard]]
    auto appendedSection() const -> std::string;

private:
    Encoding encoding;
    std::string body;
    std::string appended;
};

template <std::floating_point T>
class VTK
{
public:
    virtual ~VTK() = default;

    // The `<prefix>.<ext>.pvd` index of this Time Series.
    [[nodiscard]]
    auto pvdPath() const -> std::filesystem::path;

protected:
    // Fresh Start: creates the output folder if needed and removes this Time
    // Series' index and Snapshot files from it, plus an old `<prefix>.pvd`
    // that lists only this file type's Snapshots. Other files are left alone.
    VTK(std::filesystem::path outputFolder, std::string filePrefix, FreshStart,
        Encoding encoding, std::string fileTypeName, std::string fileExtension);

    // Resume: creates the output folder if needed, reads this Time Series'
    // index, keeps Snapshots with time <= restartTime and deletes the rest:
    // every dropped entry's file, plus Snapshot files numbered after the last
    // kept one that the index never listed (left by a crash). Numbering
    // continues after the last kept Snapshot. A missing index means an empty
    // Time Series, unless an old `<prefix>.pvd` lists only this file type's
    // Snapshots: then it is used as the index and removed once rewritten.
    // Throws before any change for a NaN restart time, or an old `<prefix>.pvd`
    // that lists anything else.
    VTK(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
        Encoding encoding, std::string fileTypeName, std::string fileExtension);

    // Throws std::invalid_argument unless `time` is finite.
    static auto checkSnapshotTime(double time) -> void;

    // Writes one Snapshot at `time`: `buildPiece` adds the <Piece> element,
    // and VTK<T> wraps it in the file, writes it under the next number and
    // rewrites the index. Returns the path written. If writing fails, the
    // Snapshot is not counted, so a retry reuses its number.
    auto writeSnapshotFile(double time, const std::function<void(SnapshotXml<T>&)>& buildPiece)
        -> std::filesystem::path;

private:
    struct Entry
    {
        double time{};
        std::string file;  // relative to the output folder
    };

    VTK(std::filesystem::path outputFolder, std::string filePrefix, Encoding encoding,
        std::string fileTypeName, std::string fileExtension);

    [[nodiscard]]
    auto legacyPvdPath() const -> std::filesystem::path;

    [[nodiscard]]
    auto isOwnSnapshot(std::string_view file) const -> bool;

    auto writePvd() const -> void;

    std::filesystem::path folder;
    std::string prefix;
    Encoding encoding;
    std::string fileType;
    std::string extension;
    std::size_t nextIndex = 0;
    std::vector<Entry> entries;
};

extern template class SnapshotXml<float>;
extern template class SnapshotXml<double>;
extern template class VTK<float>;
extern template class VTK<double>;

#endif //BASEVTK_H
