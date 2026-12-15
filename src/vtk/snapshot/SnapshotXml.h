//
// The contents of one Snapshot file: the VTK XML of its <Piece>, its numbers
// in the chosen Encoding, and the file around them. Domain language: see
// GLOSSARY.md. Design: see docs/adr/.
//
// A writer builds its <Piece> here, then hands document() to its TimeSeries.
//
// Declarations only, and standard headers only, so that code compiled by nvcc
// can include it (docs/adr/0003). The definitions live in SnapshotXml.cpp,
// compiled once for float and double.
//

#ifndef SNAPSHOTXML_H
#define SNAPSHOTXML_H

#include <concepts>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// How the numbers are stored in a Snapshot file.
enum class Encoding
{
    AppendedRaw,  // raw little-endian binary after the XML: small and fast (default)
    Ascii,        // readable text, for debugging
};

// One named DataArray of a Snapshot, before it is encoded.
template <std::floating_point T>
struct DataArray
{
    std::string name;  // empty for the Points array
    int components = 1;
    std::variant<std::vector<T>, std::vector<std::int64_t>, std::vector<std::uint8_t>> values;
};

// One Snapshot file under construction. The writer adds its <Piece> as text
// and DataArrays; document() adds the VTKFile element around it and, for
// AppendedRaw, the binary block after the XML.
template <std::floating_point T>
class SnapshotXml
{
public:
    // `fileType` is the VTK file type, such as "PolyData" or "UnstructuredGrid".
    SnapshotXml(std::string fileType, Encoding encoding);

    // Appends XML text as it is.
    auto text(std::string_view xml) -> void;

    // Appends a <DataArray> element, and for AppendedRaw its values to the
    // binary block that follows the XML.
    auto array(const DataArray<T>& array) -> void;

    // The whole file: XML declaration, VTKFile element around everything
    // added so far, and for AppendedRaw the <AppendedData> block.
    [[nodiscard]]
    auto document() const -> std::string;

private:
    std::string fileType;
    Encoding encoding;
    std::string body;
    std::string appended;
};

extern template class SnapshotXml<float>;
extern template class SnapshotXml<double>;

#endif //SNAPSHOTXML_H
