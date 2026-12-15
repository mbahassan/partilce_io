//
// Created by iqraa on 27-4-24.
//


module;

#include <tbb/parallel_pipeline.h>
#include <tbb/task_arena.h>

module UnstructuredGrid;
import std;

namespace sr = std::ranges;
namespace sv = sr::views;

UnstructuredGrid::UnstructuredGrid(const std::string_view name, std::size_t n) : VTK(name), numberOfCells(n) {
    writeHeader(vtkFileType);
}

UnstructuredGrid::~UnstructuredGrid() {
    // To allow appending PointData
    std::println(file(), "</Piece>");

    // the writeFooter moved to the destructor
    writeFooter(vtkFileType);
}

auto UnstructuredGrid::write(
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z,
    std::span<const std::size_t> Con) -> void
{
    writeHeader(vtkFileType);
    writePiece(X,Y,Z, Con);

    // writeFooter(vtkFileType); // moved to constructor
}

auto UnstructuredGrid::writeScalarField(std::string_view name, std::span<const double> scalarField) -> void {
    beginDataArray("Float64", name,1);
    for (auto scalar: scalarField) {
        std::println(file(),"{}", scalar );
    }
    endDataArray();
}

auto UnstructuredGrid::writeVectorField(std::string_view name, std::span<const double> vectorField) -> void {
    beginDataArray("Float64", name,3);
    for (auto vField: vectorField) {
        std::println(file(),"{}", vField );
    }
    endDataArray();
}

auto UnstructuredGrid::setNumberOfCells(const std::size_t nCells) -> void {
    numberOfCells = nCells;
}

auto UnstructuredGrid::writePiece(
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z,
    std::span<const std::size_t> Con) -> void
{
    auto numberOfPoints= X.size();

    std::println(file(), R"(<Piece NumberOfPoints="{}" NumberOfCells="{}">)", numberOfPoints, numberOfCells);
    writePoints(X, Y, Z);
    writeCells(Con);

}

auto UnstructuredGrid::writeCellData(std::span<const Scalar> scalarFields, std::span<const Vector> vectorFields) -> void
{
    // PointData header
    std::print(file(), "<CellData ");
    for (auto [sField, vField]: sr::zip_view(scalarFields, vectorFields)) {
        std::print(file(), R"( Scalars="{}" Vectors="{}">)", sField.name, vField.name);
    }
    std::println(file());
    // End of PointData header

    // Writing individual DataPoint associated with their names
    for (auto [sField, vField]: sr::zip_view(scalarFields, vectorFields)) {
        writeScalarField(sField.name, sField.scalarField);
        writeVectorField(vField.name, vField.vectorField);
    }

    std::println(file(), "</CellData>");
}

/*
auto UnstructuredGrid::writePoints(std::span<const double> X, std::span<const double> Y, std::span<const double> Z) -> void
{
    std::println(file(), "<Points>");

    beginDataArray("Float64", "Points",3);
    for (auto[x, y, z]: sv::zip(X, Y, Z)) {
        std::println(file(),"{} {} {}", x, y, z );
    }
    endDataArray();

    std::println(file(), "</Points>");
}*/


/*
auto UnstructuredGrid::writeCells(std::span<const std::size_t> connectivity, std::size_t nodesPerCell) -> void
{
    std::println(file(), "<Cells>");

    // connectivity
    beginDataArray("Int32", "connectivity");
    for (auto c : sv::iota(0UL, numberOfCells)) {
        for (auto k : sv::iota(0UL, nodesPerCell)) {
            std::print(file(), "{} ", connectivity[c * nodesPerCell + k]);
        }
        std::println(file());
    }
    endDataArray();

    // offset
    beginDataArray("Int32", "offsets");
    for (const auto n: sv::iota(0UL,numberOfCells))
    {
        std::println(file(),"{} ", 8*(n+1) );
    }
    endDataArray();

    // TYPE
    beginDataArray("Int32", "types");
    for (auto _: sv::iota(0UL, numberOfCells)) {
        std::println(file(),"{} ", 12 );
    }
    endDataArray();

    std::println(file(), "</Cells>");
}
*/


/// TBB TRILA
auto UnstructuredGrid::writePoints(std::span<const double> X,
                                   std::span<const double> Y,
                                   std::span<const double> Z) -> void
{
    if (Y.size() != X.size() || Z.size() != X.size())
        throw std::invalid_argument("writePoints: X, Y and Z must have the same length");

    std::println(file(), "<Points>");
    beginDataArray("Float64", "Points", 3);

    writeLinesParallel(file(), X.size(), [&](std::size_t i, std::string& out) {
        appendDouble(out, X[i]); out += ' ';
        appendDouble(out, Y[i]); out += ' ';
        appendDouble(out, Z[i]); out += '\n';
    });

    endDataArray();
    std::println(file(), "</Points>");
}

auto UnstructuredGrid::writeCells(std::span<const std::size_t> connectivity,
                                  std::size_t nodesPerCell) -> void
{
    if (connectivity.size() < numberOfCells * nodesPerCell)
        throw std::invalid_argument("writeCells: connectivity is shorter than numberOfCells * nodesPerCell");

    std::println(file(), "<Cells>");

    beginDataArray("Int32", "connectivity");
    writeLinesParallel(file(), numberOfCells, [&](std::size_t c, std::string& out) {
        for (std::size_t k = 0; k < nodesPerCell; ++k) {
            appendUInt(out, connectivity[c * nodesPerCell + k]);
            out += ' ';
        }
        out += '\n';
    });
    endDataArray();

    beginDataArray("Int32", "offsets");
    writeLinesParallel(file(), numberOfCells, [&](std::size_t c, std::string& out) {
        appendUInt(out, nodesPerCell * (c + 1));       // was hard-coded as 8 * (n + 1)
        out += '\n';
    });
    endDataArray();

    beginDataArray("Int32", "types");
    writeLinesParallel(file(), numberOfCells, [](std::size_t, std::string& out) {
        out += "12\n";                                 // VTK_HEXAHEDRON
    });
    endDataArray();

    std::println(file(), "</Cells>");
}