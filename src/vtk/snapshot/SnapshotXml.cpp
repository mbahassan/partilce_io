//
// The contents of one Snapshot file. Domain language: see GLOSSARY.md.
// Design: see docs/adr/.
//

#include "SnapshotXml.h"

#include <bit>
#include <cstring>
#include <format>
#include <iterator>
#include <type_traits>
#include <utility>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

template <typename V>
constexpr auto vtkTypeName() -> std::string_view
{
    if constexpr (std::same_as<V, float>) return "Float32";
    else if constexpr (std::same_as<V, double>) return "Float64";
    else if constexpr (std::same_as<V, std::int64_t>) return "Int64";
    else if constexpr (std::same_as<V, std::uint64_t>) return "UInt64";
    else if constexpr (std::same_as<V, std::uint8_t>) return "UInt8";
}

template <typename V>
using UnsignedOfSize = std::conditional_t<
    sizeof(V) == 1, std::uint8_t,
    std::conditional_t<sizeof(V) == 4, std::uint32_t, std::uint64_t>>;

// Appends the little-endian bytes of `value` to `out`.
template <typename V>
auto appendLittleEndian(std::string& out, V value) -> void
{
    auto bits = std::bit_cast<UnsignedOfSize<V>>(value);
    if constexpr (std::endian::native == std::endian::big) bits = std::byteswap(bits);
    char bytes[sizeof(V)];
    std::memcpy(bytes, &bits, sizeof(V));
    out.append(bytes, sizeof(V));
}

}  // namespace detail
}  // namespace

template <std::floating_point T>
SnapshotXml<T>::SnapshotXml(std::string fileType, Encoding encoding)
    : fileType(std::move(fileType)), encoding(encoding)
{
}

template <std::floating_point T>
auto SnapshotXml<T>::text(std::string_view xml) -> void
{
    body += xml;
}

template <std::floating_point T>
auto SnapshotXml<T>::array(const DataArray<T>& array) -> void
{
    std::visit([&]<typename V>(const std::vector<V>& values) {
        auto out = std::back_inserter(body);
        std::format_to(out, "        <DataArray type=\"{}\"", detail::vtkTypeName<V>());
        if (!array.name.empty()) std::format_to(out, " Name=\"{}\"", array.name);
        if (array.components != 1)
            std::format_to(out, " NumberOfComponents=\"{}\"", array.components);

        if (encoding == Encoding::Ascii) {
            body += " format=\"ascii\">\n         ";
            for (const V v : values) std::format_to(out, " {}", v);
            body += "\n        </DataArray>\n";
            return;
        }

        std::format_to(out, " format=\"appended\" offset=\"{}\"/>\n", appended.size());
        detail::appendLittleEndian(appended, static_cast<std::uint64_t>(values.size() * sizeof(V)));
        for (const V v : values) detail::appendLittleEndian(appended, v);
    }, array.values);
}

template <std::floating_point T>
auto SnapshotXml<T>::document() const -> std::string
{
    std::string out = std::format(
        "<?xml version=\"1.0\"?>\n"
        "<VTKFile type=\"{0}\" version=\"1.0\" byte_order=\"LittleEndian\" "
        "header_type=\"UInt64\">\n"
        "  <{0}>\n",
        fileType);
    out += body;
    std::format_to(std::back_inserter(out), "  </{}>\n", fileType);
    if (encoding == Encoding::AppendedRaw) {
        out += "  <AppendedData encoding=\"raw\">\n   _";
        out += appended;
        out += "\n  </AppendedData>\n";
    }
    out += "</VTKFile>\n";
    return out;
}

template class SnapshotXml<float>;
template class SnapshotXml<double>;
