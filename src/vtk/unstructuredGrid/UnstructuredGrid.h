//
// Writes CFD Meshes to VTK UnstructuredGrid (.vtu) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//
// Declarations only, including only TimeSeries.h, SnapshotXml.h and standard
// headers, so that code compiled by nvcc can include it after copying its
// data from the device to the host (docs/adr/0003). The definitions live in UnstructuredGrid.cpp,
// compiled once for float and double.
//

#ifndef UNSTRUCTUREDGRID_H
#define UNSTRUCTUREDGRID_H

#include <SnapshotXml.h>
#include <TimeSeries.h>

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The points and Cells of a CFD domain at one Snapshot. Every Cell is a
// hexahedron: `connectivity` holds its 8 corner point indices, in VTK
// hexahedron order (bottom face counter-clockwise, then the top face above it).
// Cells that share corners share points.
template <std::floating_point T>
struct Mesh
{
    std::span<const T> x, y, z;
    std::span<const std::int64_t> connectivity;
};

// A named value carried by every Cell of a Mesh: a scalar (one value per
// Cell) or a vector (x, y and z components, one value each per Cell). Build
// one with Field<T>::scalar or Field<T>::vector.
template <std::floating_point T>
struct Field
{
    static auto scalar(std::string name, std::span<const T> values) -> Field
    {
        return {std::move(name), {values}};
    }

    static auto vector(std::string name, std::span<const T> x, std::span<const T> y,
                       std::span<const T> z) -> Field
    {
        return {std::move(name), {x, y, z}};
    }

    std::string name;
    std::vector<std::span<const T>> components;  // 1 for a scalar, 3 for a vector
};

// Writes the Snapshots of one Mesh Time Series: one `<prefix>_<NNNNNN>.vtu`
// per Snapshot, indexed by `<prefix>.vtu.pvd`. Safe writes, the index, Fresh
// Start and Resume come from the TimeSeries it holds (see TimeSeries.h).
template <std::floating_point T>
class UnstructuredGrid
{
public:
    // Fresh Start: see TimeSeries.
    UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix, FreshStart start,
                     Encoding encoding = Encoding::AppendedRaw);

    // Resume: see TimeSeries.
    UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
                     Encoding encoding = Encoding::AppendedRaw);

    // Writes one Snapshot of `mesh` and its `fields` and returns the path of
    // the file written. The Mesh is passed with every Snapshot, so it may move
    // or change. Each Field becomes a cell data array, in the order given.
    //
    // Throws std::invalid_argument before any file is touched for:
    // - a time that is not finite
    // - a Mesh whose x, y and z differ in length, whose connectivity is not
    //   8 indices per Cell, or whose connectivity points outside its points
    // - a Field with the wrong number of values per Cell, an empty or repeated
    //   name, a name with an XML special character (& < > " '), or other than
    //   1 or 3 components
    // If writing fails, the Snapshot is not counted, so a retry reuses its
    // number.
    auto writeSnapshot(double time, const Mesh<T>& mesh,
                       std::span<const Field<T>> fields = {}) -> std::filesystem::path;

    // The `<prefix>.vtu.pvd` index of this Time Series.
    [[nodiscard]]
    auto pvdPath() const -> std::filesystem::path;

private:
    TimeSeries series;
    Encoding encoding;
};

extern template class UnstructuredGrid<float>;
extern template class UnstructuredGrid<double>;

#endif //UNSTRUCTUREDGRID_H
