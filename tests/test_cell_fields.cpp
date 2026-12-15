// Ticket #13: any number of named scalar and vector Fields on the Cells of a
// Mesh, written as cell data in the order given. Bad Fields are rejected
// before any file is written.

#include <UnstructuredGrid.h>

#include "check.hpp"
#include "vtp_reader.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

template <typename T>
constexpr const char* float_type = sizeof(T) == 4 ? "Float32" : "Float64";

constexpr std::array encodings{Encoding::AppendedRaw, Encoding::Ascii};

// Three unit cubes in a row along x. Point (i, j, k) has index i + 4j + 8k.
template <typename T>
struct ThreeCubes {
    std::vector<T> x, y, z;
    std::vector<std::int64_t> connectivity;
    ThreeCubes() {
        for (int k = 0; k < 2; ++k)
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 4; ++i) {
                    x.push_back(static_cast<T>(i));
                    y.push_back(static_cast<T>(j));
                    z.push_back(static_cast<T>(k));
                }
        const auto p = [](int i, int j, int k) -> std::int64_t { return i + 4 * j + 8 * k; };
        for (int c = 0; c < 3; ++c)
            for (int k = 0; k < 2; ++k)
                for (const auto& [i, j] : {std::pair{c, 0}, {c + 1, 0}, {c + 1, 1}, {c, 1}})
                    connectivity.push_back(p(i, j, k));
    }
    Mesh<T> view() const { return {x, y, z, connectivity}; }
};

// Per-Cell values for three Cells.
template <typename T>
struct Values {
    std::vector<T> pressure{1.5, 2.5, 3.5};
    std::vector<T> temperature{300, 310, 320};
    std::vector<T> u{1, 2, 3}, v{10, 20, 30}, w{100, 200, 300};
    std::vector<T> gx{0, 0, 0}, gy{0, 0, 0}, gz{-9.75, -9.75, -9.75};
    std::vector<T> two{1, 2};
};

std::string read_text(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

std::map<std::string, std::string> contents(const fs::path& folder) {
    std::map<std::string, std::string> result;
    for (const auto& entry : fs::directory_iterator(folder))
        result[entry.path().filename().string()] = read_text(entry.path());
    return result;
}

// The Names of the cell data arrays, in file order.
std::vector<std::string> cell_data_names(const fs::path& vtu) {
    const std::string xml = read_text(vtu);
    const auto begin = xml.find("<CellData>");
    const auto end = xml.find("</CellData>");
    const std::string section = xml.substr(begin, end - begin);
    std::vector<std::string> names;
    const std::regex name(R"(Name="([^"]*)\")");
    for (auto it = std::sregex_iterator(section.begin(), section.end(), name);
         it != std::sregex_iterator(); ++it)
        names.push_back((*it)[1]);
    return names;
}

template <typename T>
std::vector<double> doubles(std::initializer_list<T> values) {
    return {values.begin(), values.end()};
}

template <typename T>
void writes_scalar_and_vector_fields_on_each_cell(Encoding encoding) {
    test::TempFolder folder;
    const ThreeCubes<T> mesh;
    const Values<T> in;
    const std::array fields{Field<T>::scalar("Pressure", in.pressure),
                            Field<T>::vector("Velocity", in.u, in.v, in.w)};
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart, encoding);
    const fs::path written = writer.writeSnapshot(0.0, mesh.view(), fields);
    test::VtpFile vtu = test::read_vtu(written);

    CHECK(vtu.cell_count == 3);
    CHECK(vtu.cell_data.size() == 2);
    const auto& pressure = vtu.cell_data["Pressure"];
    CHECK(pressure.type == std::string(float_type<T>));
    CHECK(pressure.components == 1);
    CHECK(pressure.values == doubles<T>({1.5, 2.5, 3.5}));
    const auto& velocity = vtu.cell_data["Velocity"];
    CHECK(velocity.type == std::string(float_type<T>));
    CHECK(velocity.components == 3);
    CHECK(velocity.values == doubles<T>({1, 10, 100, 2, 20, 200, 3, 30, 300}));
    CHECK(pressure.format == (encoding == Encoding::Ascii ? "ascii" : "appended"));
}

template <typename T>
void writes_any_mix_of_fields_in_the_order_given(Encoding encoding) {
    const ThreeCubes<T> mesh;
    const Values<T> in;
    const auto scalar = [&](const char* name, const std::vector<T>& values) {
        return Field<T>::scalar(name, values);
    };
    const auto vector = [&](const char* name, const std::vector<T>& x, const std::vector<T>& y,
                            const std::vector<T>& z) { return Field<T>::vector(name, x, y, z); };

    const std::vector<std::vector<Field<T>>> mixes{
        {},
        {scalar("Pressure", in.pressure), scalar("Temperature", in.temperature)},
        {vector("Velocity", in.u, in.v, in.w), vector("Gravity", in.gx, in.gy, in.gz)},
        {vector("Velocity", in.u, in.v, in.w), scalar("Temperature", in.temperature),
         vector("Gravity", in.gx, in.gy, in.gz), scalar("Pressure", in.pressure)},
    };
    for (const auto& fields : mixes) {
        test::TempFolder folder;
        UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart, encoding);
        const fs::path written = writer.writeSnapshot(0.0, mesh.view(), fields);

        std::vector<std::string> expected;
        for (const auto& field : fields) expected.push_back(field.name);
        CHECK(cell_data_names(written) == expected);
        test::VtpFile vtu = test::read_vtu(written);
        CHECK(vtu.cell_data.size() == fields.size());
        for (const auto& field : fields) {
            CHECK(vtu.cell_data[field.name].components == static_cast<int>(field.components.size()));
            CHECK(vtu.cell_data[field.name].values.size() == 3 * field.components.size());
        }
        if (fields.size() == 4) CHECK(vtu.cell_data["Gravity"].values == doubles<T>(
            {0, 0, -9.75, 0, 0, -9.75, 0, 0, -9.75}));
    }
}

// Every bad Field throws std::invalid_argument naming it, and leaves the
// folder and the next Snapshot number exactly as they were.
template <typename T>
void rejects_bad_fields_before_writing() {
    test::TempFolder folder;
    const ThreeCubes<T> mesh;
    const Values<T> in;
    UnstructuredGrid<T> writer(folder.path(), "mesh", freshStart);
    writer.writeSnapshot(0.0, mesh.view());

    struct Case {
        std::vector<Field<T>> fields;
        std::string message_contains;
    };
    std::vector<Case> cases{
        {{Field<T>::scalar("Pressure", in.two)}, "\"Pressure\" has 2 values, expected 3"},
        {{Field<T>::vector("Velocity", in.u, in.two, in.w)}, "\"Velocity\" component y has 2 values"},
        {{Field<T>::scalar("", in.pressure)}, "Field 0 has an empty name"},
        {{Field<T>::scalar("Pressure", in.pressure), Field<T>::scalar("Pressure", in.temperature)},
         "\"Pressure\" is given twice"},
        {{Field<T>{"Tensor", {in.u, in.v}}}, "\"Tensor\" has 2 components"},
        {{Field<T>::scalar("a<b", in.pressure)}, "XML special character"},
    };
    for (const auto& bad : cases) {
        const auto before = contents(folder.path());
        std::string message;
        try {
            writer.writeSnapshot(1.0, mesh.view(), bad.fields);
        } catch (const std::invalid_argument& error) {
            message = error.what();
        }
        CHECK(message.find(bad.message_contains) != std::string::npos);
        CHECK(contents(folder.path()) == before);
    }
    CHECK(writer.writeSnapshot(1.0, mesh.view()) == folder.path() / "mesh_000001.vtu");
}

template <typename T>
void run_all() {
    for (const Encoding encoding : encodings) {
        writes_scalar_and_vector_fields_on_each_cell<T>(encoding);
        writes_any_mix_of_fields_in_the_order_given<T>(encoding);
    }
    rejects_bad_fields_before_writing<T>();
}

}  // namespace

int main() {
    run_all<double>();
    run_all<float>();
    return test::failures;
}
