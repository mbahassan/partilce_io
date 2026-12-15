//
// Created by iqraa on 10-02-2026.
//
module;
#include <PolyData.h>

module io;

import UnstructuredGrid;

auto io::open(
    const std::string_view name,
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z,
    std::span<const std::size_t> Connectivity, std::size_t nCells) -> void
{
    uGrid.setName(name);
    uGrid.setNumberOfCells(nCells);
    uGrid.write(X, Y, Z, Connectivity);
}

auto io::open(
    const std::string_view name,
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z) -> void
{
    pData.setName(name);
    pData.write(X, Y, Z);
}

auto io::writeScalarField(std::string_view name, std::span<const double> scalarField) -> void
{
    ScalarFields.emplace_back(name, scalarField);
};

auto io::writeVectorField(std::string_view name, std::span<const double> vectorField) -> void
{
    VectorFields.emplace_back(name, vectorField);
};


auto io::write() -> void
{
    uGrid.writeCellData(ScalarFields, VectorFields);
}

auto io::writePolyData() -> void
{
    pData.writePolyData(ScalarFields, VectorFields);
}