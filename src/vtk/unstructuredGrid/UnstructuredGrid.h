//
// Writes CFD Meshes to VTK UnstructuredGrid (.vtu) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//
// Declarations only, including only BaseVtk.h and standard headers, so that
// code compiled by nvcc can include it after copying its data from the device
// to the host (docs/adr/0003). The definitions live in UnstructuredGrid.cpp,
// compiled once for float and double.
//

#ifndef UNSTRUCTUREDGRID_H
#define UNSTRUCTUREDGRID_H

#include <BaseVtk.h>

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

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

// Writes the Snapshots of one Mesh Time Series: one `<prefix>_<NNNNNN>.vtu`
// per Snapshot, indexed by `<prefix>.vtu.pvd`. Encoding, safe writes, the
// index, Fresh Start and Resume come from VTK<T> (see BaseVtk.h).
template <std::floating_point T>
class UnstructuredGrid : public VTK<T>
{
public:
    // Fresh Start: see VTK<T>.
    UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix, FreshStart start,
                     Encoding encoding = Encoding::AppendedRaw);

    // Resume: see VTK<T>.
    UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix, Resume resume,
                     Encoding encoding = Encoding::AppendedRaw);

    // Writes one Snapshot of `mesh` and returns the path of the file written.
    // The Mesh is passed with every Snapshot, so it may move or change.
    // Throws std::invalid_argument for a time that is not finite, before any
    // file is touched. If writing fails, the Snapshot is not counted, so a
    // retry reuses its number.
    auto writeSnapshot(double time, const Mesh<T>& mesh) -> std::filesystem::path;
};

extern template class UnstructuredGrid<float>;
extern template class UnstructuredGrid<double>;

#endif //UNSTRUCTUREDGRID_H
