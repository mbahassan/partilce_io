//
// Writes CFD Meshes to VTK UnstructuredGrid (.vtu) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//

#include "UnstructuredGrid.h"

#include <cstddef>
#include <format>
#include <utility>
#include <vector>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

constexpr std::size_t cornersPerCell = 8;
constexpr std::uint8_t vtkHexahedron = 12;

}  // namespace detail
}  // namespace

template <std::floating_point T>
UnstructuredGrid<T>::UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix,
                                      FreshStart start, Encoding encoding)
    : VTK<T>(std::move(outputFolder), std::move(filePrefix), start, encoding,
             "UnstructuredGrid", "vtu")
{
}

template <std::floating_point T>
UnstructuredGrid<T>::UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix,
                                      Resume resume, Encoding encoding)
    : VTK<T>(std::move(outputFolder), std::move(filePrefix), resume, encoding,
             "UnstructuredGrid", "vtu")
{
}

template <std::floating_point T>
auto UnstructuredGrid<T>::writeSnapshot(double time, const Mesh<T>& mesh) -> std::filesystem::path
{
    VTK<T>::checkSnapshotTime(time);

    const std::size_t pointCount = mesh.x.size();
    const std::size_t cellCount = mesh.connectivity.size() / detail::cornersPerCell;

    std::vector<T> points;
    points.reserve(3 * pointCount);
    for (std::size_t i = 0; i < pointCount; ++i) {
        points.push_back(mesh.x[i]);
        points.push_back(mesh.y[i]);
        points.push_back(mesh.z[i]);
    }
    std::vector<std::int64_t> connectivity(mesh.connectivity.begin(), mesh.connectivity.end());
    std::vector<std::int64_t> offsets(cellCount);
    for (std::size_t c = 0; c < cellCount; ++c)
        offsets[c] = static_cast<std::int64_t>(detail::cornersPerCell * (c + 1));
    std::vector<std::uint8_t> types(cellCount, detail::vtkHexahedron);

    return VTK<T>::writeSnapshotFile(time, [&](SnapshotXml<T>& piece) {
        piece.text(std::format("    <Piece NumberOfPoints=\"{}\" NumberOfCells=\"{}\">\n",
                               pointCount, cellCount));
        piece.text("      <Points>\n");
        piece.array({"", 3, std::move(points)});
        piece.text("      </Points>\n      <Cells>\n");
        piece.array({"connectivity", 1, std::move(connectivity)});
        piece.array({"offsets", 1, std::move(offsets)});
        piece.array({"types", 1, std::move(types)});
        piece.text("      </Cells>\n    </Piece>\n");
    });
}

template class UnstructuredGrid<float>;
template class UnstructuredGrid<double>;
