//
// Created by iqraa on 27-4-24.
//

export module UnstructuredGrid;

import std;
import VTK;



export class UnstructuredGrid :public VTK
{
public:
    UnstructuredGrid() = default;

    explicit UnstructuredGrid(std::string_view name, std::size_t nCells);

    /// Default Destructor
    ~UnstructuredGrid() override;

    auto write(std::span<const double> X,  std::span<const double> Y, std::span<const double> Z,std::span<const std::size_t> Conn) -> void;

    auto setNumberOfCells(std::size_t nCells) -> void;

    auto writeCellData(std::span<const Scalar> scalarField, std::span<const Vector> vectorField) -> void;

private:
    auto writePiece(std::span<const double> X,  std::span<const double> Y, std::span<const double> Z,
        std::span<const std::size_t> Con) -> void;

    auto writePoints(std::span<const double> X,std::span<const double> Y,std::span<const double> Z) -> void;

    auto writeCells(std::span<const std::size_t> connectivity, std::size_t nodesPerCell=8) -> void;

    auto writeScalarField(std::string_view name, std::span<const double> scalarField) -> void;

    auto writeVectorField(std::string_view name, std::span<const double> vectorField) -> void;

    const std::string vtkFileType = "UnstructuredGrid";

    std::size_t numberOfCells = 0;
};

