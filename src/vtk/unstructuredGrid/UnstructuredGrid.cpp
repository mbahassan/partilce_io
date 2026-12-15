//
// Writes CFD Meshes to VTK UnstructuredGrid (.vtu) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//

#include "UnstructuredGrid.h"

#include <cstddef>
#include <format>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

constexpr std::size_t cornersPerCell = 8;
constexpr std::uint8_t vtkHexahedron = 12;

// Checks a Snapshot's Mesh, so nothing is written for a bad one.
template <std::floating_point T>
auto validate(const Mesh<T>& mesh) -> void
{
    const std::size_t points = mesh.x.size();
    if (mesh.y.size() != points || mesh.z.size() != points)
        throw std::invalid_argument(std::format(
            "Mesh has {} x, {} y and {} z values; they must match",
            points, mesh.y.size(), mesh.z.size()));
    if (mesh.connectivity.size() % cornersPerCell != 0)
        throw std::invalid_argument(std::format(
            "Mesh connectivity has {} values, not a multiple of {} (corners per Cell)",
            mesh.connectivity.size(), cornersPerCell));
    for (std::size_t i = 0; i < mesh.connectivity.size(); ++i)
        if (mesh.connectivity[i] < 0 || static_cast<std::size_t>(mesh.connectivity[i]) >= points)
            throw std::invalid_argument(std::format(
                "Mesh connectivity[{}] (Cell {}, corner {}) is {}, outside its {} points",
                i, i / cornersPerCell, i % cornersPerCell, mesh.connectivity[i], points));
}

// Checks every Field of a Snapshot, so nothing is written for a bad one.
template <std::floating_point T>
auto validate(std::span<const Field<T>> fields, std::size_t cellCount) -> void
{
    for (std::size_t f = 0; f < fields.size(); ++f) {
        const Field<T>& field = fields[f];
        if (field.name.empty())
            throw std::invalid_argument(std::format("Field {} has an empty name", f));
        if (field.name.find_first_of("&<>\"'") != std::string::npos)
            throw std::invalid_argument(std::format(
                "Field name {:?} contains an XML special character (one of & < > \" ')",
                field.name));
        for (std::size_t g = 0; g < f; ++g)
            if (fields[g].name == field.name)
                throw std::invalid_argument(std::format(
                    "Field {:?} is given twice (Fields {} and {})", field.name, g, f));
        if (field.components.size() != 1 && field.components.size() != 3)
            throw std::invalid_argument(std::format(
                "Field {:?} has {} components; a Field is a scalar (1) or a vector (3)",
                field.name, field.components.size()));
        constexpr std::string_view axes = "xyz";
        for (std::size_t c = 0; c < field.components.size(); ++c)
            if (field.components[c].size() != cellCount)
                throw std::invalid_argument(std::format(
                    "Field {:?}{} has {} values, expected {} (one per Cell)", field.name,
                    field.components.size() == 3 ? std::format(" component {}", axes[c]) : "",
                    field.components[c].size(), cellCount));
    }
}

// The values of `field` interleaved per Cell (x, y, z, x, y, z, ... for a vector).
template <std::floating_point T>
auto interleaved(const Field<T>& field, std::size_t cellCount) -> std::vector<T>
{
    std::vector<T> values;
    values.reserve(cellCount * field.components.size());
    for (std::size_t c = 0; c < cellCount; ++c)
        for (const auto& component : field.components) values.push_back(component[c]);
    return values;
}

}  // namespace detail
}  // namespace

template <std::floating_point T>
UnstructuredGrid<T>::UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix,
                                      FreshStart start, Encoding encoding)
    : series(std::move(outputFolder), std::move(filePrefix), "vtu", start), encoding(encoding)
{
}

template <std::floating_point T>
UnstructuredGrid<T>::UnstructuredGrid(std::filesystem::path outputFolder, std::string filePrefix,
                                      Resume resume, Encoding encoding)
    : series(std::move(outputFolder), std::move(filePrefix), "vtu", resume), encoding(encoding)
{
}

template <std::floating_point T>
auto UnstructuredGrid<T>::pvdPath() const -> std::filesystem::path
{
    return series.pvdPath();
}

template <std::floating_point T>
auto UnstructuredGrid<T>::writeSnapshot(double time, const Mesh<T>& mesh,
                                        std::span<const Field<T>> fields)
    -> std::filesystem::path
{
    detail::validate(mesh);

    const std::size_t pointCount = mesh.x.size();
    const std::size_t cellCount = mesh.connectivity.size() / detail::cornersPerCell;
    detail::validate(fields, cellCount);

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

    SnapshotXml<T> piece("UnstructuredGrid", encoding);
    {
        piece.text(std::format("    <Piece NumberOfPoints=\"{}\" NumberOfCells=\"{}\">\n",
                               pointCount, cellCount));
        piece.text("      <CellData>\n");
        for (const Field<T>& field : fields)
            piece.array({field.name, static_cast<int>(field.components.size()),
                         detail::interleaved(field, cellCount)});
        piece.text("      </CellData>\n      <Points>\n");
        piece.array({"", 3, std::move(points)});
        piece.text("      </Points>\n      <Cells>\n");
        piece.array({"connectivity", 1, std::move(connectivity)});
        piece.array({"offsets", 1, std::move(offsets)});
        piece.array({"types", 1, std::move(types)});
        piece.text("      </Cells>\n    </Piece>\n");
    }
    return series.write(time, piece.document());
}

template class UnstructuredGrid<float>;
template class UnstructuredGrid<double>;
