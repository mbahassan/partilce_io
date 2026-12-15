//
// Created by iqraa on 27-4-24.
//


#include "PolyData.h"

import std;

namespace sr = std::ranges;
namespace sv = sr::views;

PolyData::PolyData(std::string_view name): VTK(name)  {}

PolyData::~PolyData() {
    // To allow appending PointData
    std::println(file(), "</Piece>");

    // the writeFooter moved to the destructor
    writeFooter(vtkFileType);
}

auto PolyData::write(
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z) -> void
{
    writeHeader(vtkFileType);
    writePiece(X, Y, Z);
}

auto PolyData::writePolyData(std::span<const Scalar> scalarFields, std::span<const Vector> vectorFields) -> void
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
        // writeVectorField(vField.name, vField.vectorField);
    }

    std::println(file(), "</CellData>");
}

auto PolyData::writePiece(
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z) -> void
{
    auto numberOfPoints= X.size();
    size_t NumberOfLines, NumberOfStrips, NumberOfPolys = 0;
    std::println(file(), R"(<Piece NumberOfPoints="{}" NumberOfVerts="{}" NumberOfLines="{}" NumberOfStrips="{}" NumberOfPolys="{}">)", numberOfPoints, numberOfPoints, NumberOfLines, NumberOfStrips, NumberOfPolys);
    writePoints(X, Y, Z);
    // writeCells(Con);
}


auto PolyData::writePoints(std::span<const double> X, std::span<const double> Y, std::span<const double> Z) -> void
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

    /// vert
    std::println(file(), "<Verts>");

    beginDataArray("Int32", "connectivity");
    writeLinesParallel(file(), X.size(), [&](std::size_t c, std::string& out) {
        for (std::size_t k = 0; k < X.size(); ++k) {
            appendUInt(out, k);
            out += ' ';
        }
        out += '\n';
    });
    endDataArray();

    beginDataArray("Int32", "offsets");
    writeLinesParallel(file(), X.size()+1, [&](std::size_t c, std::string& out) {
        appendUInt(out,  (c + 1));       // was hard-coded as 8 * (n + 1)
        out += '\n';
    });
    endDataArray();
    std::println(file(), "</Verts>");
}

auto PolyData::writeScalarField(std::string_view name, std::span<const double> scalarField) -> void {
    beginDataArray("Float64", name,1);
    for (auto scalar: scalarField) {
        std::println(file(),"{}", scalar );
    }
    endDataArray();
}
