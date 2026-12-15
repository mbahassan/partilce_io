//
// Created by iqraa on 27-4-24.
//

#ifndef PolyData_H
#define PolyData_H

#include <string>
import std;
import VTK;



class PolyData: public VTK
{
public:
    PolyData() = default;

    explicit PolyData(std::string_view name);

    /// Default Destructor
    ~PolyData() override;

    auto write( std::span<const double> X,
                std::span<const double> Y,
                std::span<const double> Z) -> void;

    auto writePolyData(std::span<const Scalar> scalarFields, std::span<const Vector> vectorFields) -> void;
private:


    auto writePiece(
    std::span<const double> X,
    std::span<const double> Y,
    std::span<const double> Z) -> void;

    auto writePoints(std::span<const double> X, std::span<const double> Y, std::span<const double> Z) -> void;

    auto writeScalarField(std::string_view name, std::span<const double> scalarField) -> void;

    constexpr static auto vtkFileType = "PolyData";
};

#endif //PolyData_H
