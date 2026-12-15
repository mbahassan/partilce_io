//
// Writes the state of simulated Particles to VTK PolyData (.vtp) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//
// Declarations only, and standard headers only, so that code compiled by nvcc
// can include it after copying its data from the device to the host
// (docs/adr/0003). The definitions live in PolyData.cpp, compiled once for
// float and double.
//

#ifndef POLYDATA_H
#define POLYDATA_H

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

// How the numbers are stored in a Snapshot file.
enum class Encoding
{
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

inline constexpr FreshStart freshStart{};

// Start mode: continue an existing Time Series from `restartTime`, keeping
// Snapshots taken at or before it and deleting later ones (docs/adr/0002).
struct Resume
{
    explicit Resume(double time) : restartTime(time) {}
    double restartTime;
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
    std::span<const std::int64_t> shapeIndex;
    std::span<const T> scale = {};          // optional: empty means every Scale is 1
    std::span<const T> temperature = {};    // optional: empty means not written
    std::span<const T> concentration = {};  // optional: empty means not written
};

// Writes the Snapshots of one Time Series: one `<prefix>_<NNNNNN>.vtp` per
// Snapshot, and a `<prefix>.pvd` index rewritten after every Snapshot.
template <std::floating_point T>
class PolyData
{
public:
    // Fresh Start: creates the output folder if needed and removes this prefix's
    // `.pvd` and Snapshot files from it. Other files are left alone.
    PolyData(std::filesystem::path outputFolder, std::string filePrefix, FreshStart,
             Encoding encoding = Encoding::AppendedRaw);

    // Resume: creates the output folder if needed, reads this prefix's `.pvd`,
    // keeps Snapshots with time <= restartTime and deletes the rest: every
    // dropped entry's file, plus Snapshot files numbered after the last kept
    // one that the `.pvd` never listed (left by a crash). Numbering continues
    // after the last kept Snapshot. A missing `.pvd` means an empty Time Series.
    // Throws std::invalid_argument for a NaN restart time, before any change.
    PolyData(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
             Encoding encoding = Encoding::AppendedRaw);

    // The `.pvd` index of this Time Series.
    [[nodiscard]]
    auto pvdPath() const -> std::filesystem::path;

    // Writes one Snapshot and returns the path of the file written.
    // Throws std::invalid_argument for bad input (including a time that is not
    // finite) before any file is touched, leaving the folder and the Time
    // Series exactly as they were. If writing fails, the Snapshot is not
    // counted, so a retry reuses its number.
    auto writeSnapshot(double time,
                       std::span<const ShapeTemplate<T>> templates,
                       const Particles<T>& particles) -> std::filesystem::path;

private:
    struct Entry
    {
        double time{};
        std::string file;  // relative to the output folder
    };

    auto readPvdEntries() const -> std::vector<Entry>;

    auto writePvd() const -> void;

    std::filesystem::path folder;
    std::string prefix;
    Encoding encoding;
    std::size_t nextIndex = 0;
    std::vector<Entry> entries;
};

extern template class PolyData<float>;
extern template class PolyData<double>;

#endif //POLYDATA_H
