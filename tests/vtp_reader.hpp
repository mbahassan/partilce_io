#pragma once

// Test-only reader: parses a .vtp or .vtu file written by the writers back into
// arrays, so tests can check the output without depending on the writers' internals.
// Supports the ASCII and appended raw (little-endian, UInt64 header) encodings.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace test {

struct VtpArray {
    std::string type;
    std::string format;
    int components = 1;
    std::vector<double> values;
};

struct VtpFile {
    std::string file_type;  // the <VTKFile type=...>: PolyData or UnstructuredGrid
    std::string byte_order;
    std::string header_type;
    std::string appended_encoding;  // empty when there is no <AppendedData>
    std::size_t point_count = 0;
    std::size_t poly_count = 0;
    std::size_t cell_count = 0;  // NumberOfCells, for .vtu
    VtpArray points;
    std::vector<std::int64_t> connectivity;
    std::vector<std::int64_t> offsets;
    std::map<std::string, VtpArray> cell_data;
    std::map<std::string, VtpArray> cells;  // .vtu <Cells>: connectivity, offsets, types
};

namespace detail {

inline std::string attribute(const std::string& tag, const std::string& name) {
    const std::string key = " " + name + "=\"";
    const auto start = tag.find(key);
    if (start == std::string::npos) return {};
    const auto value_start = start + key.size();
    return tag.substr(value_start, tag.find('"', value_start) - value_start);
}

inline std::string tag_at(const std::string& xml, std::size_t open) {
    return xml.substr(open, xml.find('>', open) - open);
}

inline std::vector<double> parse_numbers(const std::string& text) {
    std::vector<double> values;
    std::istringstream in(text);
    for (double v; in >> v;) values.push_back(v);
    return values;
}

// Reads one little-endian value of type V at `pos` (tests run on little-endian hosts).
template <typename V>
V read_raw(const std::string& data, std::size_t pos) {
    if (pos + sizeof(V) > data.size()) throw std::runtime_error("appended data truncated");
    V value;
    std::memcpy(&value, data.data() + pos, sizeof(V));
    return value;
}

template <typename V>
std::vector<double> decode_block(const std::string& data, std::size_t pos, std::uint64_t bytes) {
    if (bytes % sizeof(V) != 0) throw std::runtime_error("appended block size mismatch");
    std::vector<double> values;
    for (std::uint64_t i = 0; i < bytes / sizeof(V); ++i)
        values.push_back(static_cast<double>(read_raw<V>(data, pos + i * sizeof(V))));
    return values;
}

inline std::vector<double> parse_appended(const std::string& xml, std::size_t data_start,
                                          std::size_t offset, const std::string& type) {
    const std::size_t pos = data_start + offset;
    const auto bytes = read_raw<std::uint64_t>(xml, pos);
    if (type == "Float32") return decode_block<float>(xml, pos + 8, bytes);
    if (type == "Float64") return decode_block<double>(xml, pos + 8, bytes);
    if (type == "Int64") return decode_block<std::int64_t>(xml, pos + 8, bytes);
    if (type == "UInt8") return decode_block<std::uint8_t>(xml, pos + 8, bytes);
    throw std::runtime_error("unsupported DataArray type " + type);
}

}  // namespace detail

inline VtpFile read_vtp(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    const std::string xml{std::istreambuf_iterator<char>(file), {}};

    VtpFile result;
    const std::string root = detail::tag_at(xml, xml.find("<VTKFile"));
    result.file_type = detail::attribute(root, "type");
    result.byte_order = detail::attribute(root, "byte_order");
    result.header_type = detail::attribute(root, "header_type");

    // Appended raw data starts right after the '_' following <AppendedData ...>.
    const auto appended_tag = xml.find("<AppendedData");
    std::size_t data_start = std::string::npos;
    if (appended_tag != std::string::npos) {
        result.appended_encoding = detail::attribute(detail::tag_at(xml, appended_tag), "encoding");
        data_start = xml.find('_', xml.find('>', appended_tag)) + 1;
    }
    const std::size_t xml_end = appended_tag == std::string::npos ? xml.size() : appended_tag;

    const auto piece_start = xml.find("<Piece ");
    if (piece_start == std::string::npos) throw std::runtime_error("no <Piece> in " + path.string());
    const std::string piece = detail::tag_at(xml, piece_start);
    result.point_count = std::stoull(detail::attribute(piece, "NumberOfPoints"));
    const auto count = [&](const char* name) -> std::size_t {
        const std::string value = detail::attribute(piece, name);
        return value.empty() ? 0 : std::stoull(value);
    };
    result.poly_count = count("NumberOfPolys");
    result.cell_count = count("NumberOfCells");

    // Walk the DataArrays, remembering which section (Points, CellData, Polys, Cells) each sits in.
    std::string section;
    for (std::size_t pos = piece_start; pos < xml_end;) {
        const auto open = xml.find('<', pos);
        if (open == std::string::npos || open >= xml_end) break;
        const auto close = xml.find('>', open);
        const std::string tag = xml.substr(open, close - open);
        pos = close + 1;

        for (const char* name : {"Points", "CellData", "PointData", "Polys", "Verts", "Lines", "Strips", "Cells"})
            if (tag == std::string("<") + name) section = name;
        if (!tag.starts_with("<DataArray")) continue;

        VtpArray array;
        array.type = detail::attribute(tag, "type");
        array.format = detail::attribute(tag, "format");
        const std::string components = detail::attribute(tag, "NumberOfComponents");
        array.components = components.empty() ? 1 : std::stoi(components);

        if (array.format == "ascii") {
            const auto end = xml.find("</DataArray>", pos);
            array.values = detail::parse_numbers(xml.substr(pos, end - pos));
            pos = end;
        } else if (array.format == "appended") {
            if (data_start == std::string::npos)
                throw std::runtime_error("appended DataArray without <AppendedData>");
            array.values = detail::parse_appended(
                xml, data_start, std::stoull(detail::attribute(tag, "offset")), array.type);
        } else {
            throw std::runtime_error("unsupported DataArray format " + array.format);
        }

        const std::string name = detail::attribute(tag, "Name");
        if (section == "Points") {
            result.points = std::move(array);
        } else if (section == "CellData") {
            result.cell_data[name] = std::move(array);
        } else if (section == "Polys") {
            auto& target = name == "connectivity" ? result.connectivity : result.offsets;
            for (const double v : array.values) target.push_back(static_cast<std::int64_t>(v));
        } else if (section == "Cells") {
            result.cells[name] = std::move(array);
        }
    }
    return result;
}

// A .vtu has the same layout; the result's `cells` holds its <Cells> arrays.
inline VtpFile read_vtu(const std::filesystem::path& path) { return read_vtp(path); }

struct PvdEntry {
    double time = 0;
    std::string file;
};

// Parses a .pvd file into its (time, file) entries, in file order.
inline std::vector<PvdEntry> read_pvd(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    const std::string xml{std::istreambuf_iterator<char>(file), {}};
    if (xml.find("type=\"Collection\"") == std::string::npos)
        throw std::runtime_error("not a Collection: " + path.string());

    std::vector<PvdEntry> entries;
    for (auto pos = xml.find("<DataSet"); pos != std::string::npos; pos = xml.find("<DataSet", pos + 1)) {
        const std::string tag = detail::tag_at(xml, pos);
        entries.push_back({std::stod(detail::attribute(tag, "timestep")), detail::attribute(tag, "file")});
    }
    return entries;
}

inline std::vector<double> pvd_times(const std::vector<PvdEntry>& entries) {
    std::vector<double> result;
    for (const auto& entry : entries) result.push_back(entry.time);
    return result;
}

inline std::vector<std::string> pvd_files(const std::vector<PvdEntry>& entries) {
    std::vector<std::string> result;
    for (const auto& entry : entries) result.push_back(entry.file);
    return result;
}

}  // namespace test
