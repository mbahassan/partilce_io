//
// A Time Series: the Snapshot files of one file type from one run, and the
// index that lists them. Domain language: see GLOSSARY.md. Design: see
// docs/adr/.
//
// TimeSeries owns everything about a Time Series that is not about what is
// inside a Snapshot: the output folder, the numbered Snapshot files
// `<prefix>_<NNNNNN>.<extension>`, the `<prefix>.<extension>.pvd` index
// (docs/adr/0004), Fresh Start and Resume (docs/adr/0002), and crash-safe
// writes. The writers (PolyData, UnstructuredGrid) each hold one and hand it
// finished Snapshot files; it can also keep a Time Series of any other files.
//
// Crash-safe writes: every file is written to a hidden temporary file beside
// it, `.<file name>.tmp`, then renamed into place, so a Snapshot file or the
// index is never left truncated. A crash can leave such a temporary file
// behind; it is never read and is replaced by the next write.
//
// Declarations only, and standard headers only, so that code compiled by nvcc
// can include it (docs/adr/0003). The definitions live in TimeSeries.cpp.
//

#ifndef TIMESERIES_H
#define TIMESERIES_H

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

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

class TimeSeries
{
public:
    // Fresh Start: creates the output folder if needed and removes this Time
    // Series' index and Snapshot files from it, plus an old `<prefix>.pvd`
    // that lists only this file type's Snapshots. Other files are left alone.
    //
    // Throws std::invalid_argument, before touching anything, for a prefix
    // that is empty or contains a path separator or XML special character
    // (/ \ & < > " '), or an extension that is empty or not letters and
    // digits only.
    TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
               std::string fileExtension, FreshStart);

    // Resume: creates the output folder if needed, reads this Time Series'
    // index, keeps Snapshots with time <= restartTime and deletes the rest:
    // every dropped entry's file, plus Snapshot files numbered after the last
    // kept one that the index never listed (left by a crash). Numbering
    // continues after the last kept Snapshot. The index is rewritten before
    // anything is deleted. A missing index means an empty Time Series, unless
    // an old `<prefix>.pvd` lists only this file type's Snapshots: then it is
    // used as the index and removed once rewritten.
    //
    // Throws, before any change, for the prefix and extension errors above, a
    // NaN restart time (std::invalid_argument), or an old `<prefix>.pvd` that
    // lists anything else (std::runtime_error).
    TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
               std::string fileExtension, Resume resume);

    // Writes `contents` as the next Snapshot, at `time`, and rewrites the
    // index. Returns the path written.
    //
    // Throws std::invalid_argument, before touching anything, unless `time` is
    // finite. If writing fails, the Snapshot is not counted, so a retry reuses
    // its number.
    auto write(double time, std::string_view contents) -> std::filesystem::path;

    // The `<prefix>.<extension>.pvd` index of this Time Series.
    [[nodiscard]]
    auto pvdPath() const -> std::filesystem::path;

private:
    struct Entry
    {
        double time{};
        std::string file;  // relative to the output folder
    };

    TimeSeries(std::filesystem::path outputFolder, std::string filePrefix,
               std::string fileExtension);

    [[nodiscard]]
    auto legacyPvdPath() const -> std::filesystem::path;

    [[nodiscard]]
    auto isOwnSnapshot(std::string_view file) const -> bool;

    auto writePvd() const -> void;

    std::filesystem::path folder;
    std::string prefix;
    std::string extension;
    std::size_t nextIndex = 0;
    std::vector<Entry> entries;
};

#endif //TIMESERIES_H
