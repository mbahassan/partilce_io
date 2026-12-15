//
// Created by iqraa on 5-7-24.
//
module;
#include <PolyData.h>

export module io;
import std;
import UnstructuredGrid;


namespace io
{
    std::vector<Scalar> ScalarFields;
    std::vector<Vector> VectorFields;

    UnstructuredGrid uGrid;
    PolyData pData;

    export
    auto open(
        std::string_view name,
        std::span<const double> X,
        std::span<const double> Y,
        std::span<const double> Z,
        std::span<const std::size_t> Connectivity, std::size_t nCells) -> void;

    export
    auto open(
    std::string_view name,
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z) -> void;

    export
    auto writeScalarField(std::string_view name, std::span<const double> scalarField) -> void;

    export
    auto writeVectorField(std::string_view name, std::span<const double> vectorField) -> void;

    export
    auto write() -> void ;

    export
    auto writePolyData() -> void;
}

