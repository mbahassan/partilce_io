//
// Writes the state of simulated Particles to VTK PolyData (.vtp) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//
// Declarations only, including only TimeSeries.h, SnapshotXml.h and standard
// headers, so that code compiled by nvcc can include it after copying its
// data from the device to the host (docs/adr/0003). The definitions live in
// PolyData.cpp, compiled once for float and double.
//

#ifndef POLYDATA_H
#define POLYDATA_H

#include <SnapshotXml.h>
#include <TimeSeries.h>

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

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

// Writes the Snapshots of one Particle Time Series: one `<prefix>_<NNNNNN>.vtp`
// per Snapshot, indexed by `<prefix>.vtp.pvd`. Safe writes, the index, Fresh
// Start and Resume come from the TimeSeries it holds (see TimeSeries.h).
template <std::floating_point T>
class PolyData
{
public:
    // Fresh Start: see TimeSeries.
    PolyData(std::filesystem::path outputFolder, std::string filePrefix, FreshStart start,
             Encoding encoding = Encoding::AppendedRaw);

    // Resume: see TimeSeries.
    PolyData(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
             Encoding encoding = Encoding::AppendedRaw);

    // Writes one Snapshot and returns the path of the file written.
    // Throws std::invalid_argument for bad input (including a time that is not
    // finite) before any file is touched, leaving the folder and the Time
    // Series exactly as they were. If writing fails, the Snapshot is not
    // counted, so a retry reuses its number.
    auto writeSnapshot(double time,
                       std::span<const ShapeTemplate<T>> templates,
                       const Particles<T>& particles) -> std::filesystem::path;

    // The `<prefix>.vtp.pvd` index of this Time Series.
    [[nodiscard]]
    auto pvdPath() const -> std::filesystem::path;

private:
    TimeSeries series;
    Encoding encoding;
};

extern template class PolyData<float>;
extern template class PolyData<double>;

#endif //POLYDATA_H
