//
// Created by iqraa on 27-4-24.
//

module;

#include <tbb/parallel_pipeline.h>
#include <tbb/task_arena.h>

export module VTK;

import std;
import File;


// namespace {

constexpr std::size_t linesPerChunk = 1uz << 14;

struct Range { std::size_t first = 0, last = 0; };

// Formats `count` lines in parallel and writes them to `os` strictly in order.
// formatLine(i, out) must append line i, including its '\n', to `out`.
export
template <class FormatLine>
auto writeLinesParallel(std::ostream& os, std::size_t count, FormatLine formatLine) -> void
{
    if (count <= linesPerChunk) {                    // small: pipeline overhead is not worth it
        std::string buf;
        for (std::size_t i = 0; i < count; ++i) formatLine(i, buf);
        os.write(buf.data(), static_cast<std::streamsize>(buf.size()));
        return;
    }

    std::size_t next = 0;

    auto source = tbb::make_filter<void, Range>(
        tbb::filter_mode::serial_in_order,
        [&](tbb::flow_control& fc) -> Range {
            if (next >= count) { fc.stop(); return {}; }
            const Range r{next, std::min(count, next + linesPerChunk)};
            next = r.last;
            return r;
        });

    auto format = tbb::make_filter<Range, std::string>(
        tbb::filter_mode::parallel,
        [&](Range r) {
            std::string buf;
            buf.reserve((r.last - r.first) * 48);
            for (std::size_t i = r.first; i < r.last; ++i) formatLine(i, buf);
            return buf;
        });

    auto sink = tbb::make_filter<std::string, void>(
        tbb::filter_mode::serial_in_order,
        [&](const std::string& s) { os.write(s.data(), static_cast<std::streamsize>(s.size())); });

    tbb::parallel_pipeline(2 * tbb::this_task_arena::max_concurrency(), source & format & sink);
}

// std::to_chars is much cheaper than std::format; the text is the same as "{}"
export
auto appendDouble(std::string& s, double v) -> void
{
    char tmp[32];
    s.append(tmp, std::to_chars(tmp, tmp + sizeof tmp, v).ptr);
}

export
auto appendUInt(std::string& s, std::size_t v) -> void
{
    char tmp[24];
    s.append(tmp, std::to_chars(tmp, tmp + sizeof tmp, v).ptr);
}

// } // namespace

export
struct Scalar {
    std::string_view name;
    std::span<const double> scalarField;
};

export
struct Vector {
    std::string_view name;
    std::span<const double> vectorField;
};

export class VTK
{
public:
    VTK();

    explicit VTK(std::string_view name);

    /// Default Destructor
    virtual ~VTK() = default;

    auto setName(std::string_view name) -> void;

    // Core VTK file writing methods
    auto writeHeader(const std::string& vtkFileType) -> void;

    // Header
    auto writeFooter(const std::string& vtkFileType)  -> void;

    auto writeScalarField(const std::string& scaleName, std::span<const double> scalaField) -> void;

    auto writeVectorField(const std::string& vectorName, std::span<const double> vectorFields) -> void;

    auto beginDataArray(std::string_view type, std::string_view name, int components=1) -> void;

    auto endDataArray() ->void ;

    // std::ostream& os;
    File file;
};
