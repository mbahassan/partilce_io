//
// Created by iqraa on 27-4-24.
//


module VTK;

VTK::VTK() : file() {};

VTK::VTK(const std::string_view name) : file(name) {}

auto VTK::setName(std::string_view name) -> void
{
    file.setName(name);
}

auto VTK::writeHeader(const std::string& vtkFileType)  -> void
{
    std::println(file(), R"(<?xml version="1.0"?>)");
    std::println(file(), R"(<VTKFile type="{}" version="0.1" byte_order="LittleEndian">)", vtkFileType);
    std::println(file(), "<{}>", vtkFileType);
}

auto VTK::writeFooter(const std::string& vtkFileType)  -> void
{
    std::println(file(),"</{}>", vtkFileType);
    std::println(file(), "</VTKFile>");
}


auto VTK::writeScalarField(const std::string& scaleName, std::span<const double> scalarFields)  -> void
{
    std::println(file(), R"(<DataArray type="Float64" Name="{}" format="ascii">)", scaleName);
    for (double s : scalarFields)
        std::print(file(), "{} ", s);
    std::println(file());
    std::println(file(), "</DataArray>");
}

auto VTK::writeVectorField(const std::string& vectorName, std::span<const double> vectorFields)  -> void
{
    namespace sv = std::views;

    std::println(file(), R"(<DataArray type="Float64" Name="{}" NumberOfComponents="3" format="ascii">)", vectorName);
    for (double v : vectorFields )
        std::print(file(), "{} ", v);

    std::println(file());
    std::println(file(), "</DataArray>");
}

auto VTK::beginDataArray(std::string_view type, std::string_view name, int components) ->void
{
    if (components > 1)
        std::println(file(), R"(<DataArray type="{}" Name="{}" NumberOfComponents="{}" format="ascii">)", type, name,components);
    else
        std::println(file(), R"(<DataArray type="{}" Name="{}" format="ascii">)", type, name);
}

auto VTK::endDataArray() ->void
{
    std::println(file(), "</DataArray>");
}
