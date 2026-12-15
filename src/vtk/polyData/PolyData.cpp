//
// Writes the state of simulated Particles to VTK PolyData (.vtp) files.
// Domain language: see GLOSSARY.md. Design: see docs/adr/.
//

#include "PolyData.h"

#include <cmath>
#include <cstddef>
#include <format>
#include <initializer_list>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

// Internal to this file: nothing here is visible to other libraries.
namespace {
namespace detail {

struct Vec3
{
    double x, y, z;
};

struct Quaternion
{
    double w, x, y, z;
};

// Scales q to unit length, so rounding drift doesn't distort the drawn shape.
auto normalized(Quaternion q) -> Quaternion
{
    const double length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return {q.w / length, q.x / length, q.y / length, q.z / length};
}

// Rotates v by the unit quaternion q: v' = v + 2w(q×v) + 2q×(q×v).
auto rotate(Quaternion q, Vec3 v) -> Vec3
{
    const Vec3 t{2.0 * (q.y * v.z - q.z * v.y),
                 2.0 * (q.z * v.x - q.x * v.z),
                 2.0 * (q.x * v.y - q.y * v.x)};
    return {v.x + q.w * t.x + (q.y * t.z - q.z * t.y),
            v.y + q.w * t.y + (q.z * t.x - q.x * t.z),
            v.z + q.w * t.z + (q.x * t.y - q.y * t.x)};
}

// Copies each Particle's values onto its Faces: `owner[f]` is the Particle of
// Face f, and the components are interleaved (e.g. vx, vy, vz per Face).
template <typename V>
auto perFace(const std::vector<std::int64_t>& owner,
             std::initializer_list<std::span<const V>> components) -> std::vector<V>
{
    std::vector<V> values;
    values.reserve(owner.size() * components.size());
    for (const std::int64_t p : owner)
        for (const auto& component : components)
            values.push_back(component[static_cast<std::size_t>(p)]);
    return values;
}

// Throws std::invalid_argument unless `span` is empty (when `optional`) or has
// exactly `count` values.
template <typename V>
auto checkLength(std::span<const V> span, std::size_t count, std::string_view name,
                 bool optional = false) -> void
{
    if (optional && span.empty()) return;
    if (span.size() != count)
        throw std::invalid_argument(std::format(
            "Particles::{} has {} values, expected {} (one per Particle, from x){}",
            name, span.size(), count, optional ? " or none" : ""));
}

// Checks every input of a Snapshot, so nothing is written for bad input.
template <std::floating_point T>
auto validate(std::span<const ShapeTemplate<T>> templates, const Particles<T>& p) -> void
{
    for (std::size_t s = 0; s < templates.size(); ++s) {
        const ShapeTemplate<T>& shape = templates[s];
        const std::size_t vertices = shape.x.size();
        if (shape.y.size() != vertices || shape.z.size() != vertices)
            throw std::invalid_argument(std::format(
                "Shape Template {} has {} x, {} y and {} z values; they must match",
                s, vertices, shape.y.size(), shape.z.size()));
        if (shape.conn.size() % 3 != 0)
            throw std::invalid_argument(std::format(
                "Shape Template {} has {} CONN values, not a multiple of 3", s, shape.conn.size()));
        for (std::size_t i = 0; i < shape.conn.size(); ++i)
            if (shape.conn[i] < 0 || static_cast<std::size_t>(shape.conn[i]) >= vertices)
                throw std::invalid_argument(std::format(
                    "Shape Template {} CONN[{}] is {}, outside its {} vertices",
                    s, i, shape.conn[i], vertices));
    }

    const std::size_t n = p.x.size();
    checkLength(p.y, n, "y");
    checkLength(p.z, n, "z");
    checkLength(p.qw, n, "qw");
    checkLength(p.qx, n, "qx");
    checkLength(p.qy, n, "qy");
    checkLength(p.qz, n, "qz");
    checkLength(p.vx, n, "vx");
    checkLength(p.vy, n, "vy");
    checkLength(p.vz, n, "vz");
    checkLength(p.wx, n, "wx");
    checkLength(p.wy, n, "wy");
    checkLength(p.wz, n, "wz");
    checkLength(p.shapeIndex, n, "shapeIndex");
    checkLength(p.scale, n, "scale", true);
    checkLength(p.temperature, n, "temperature", true);
    checkLength(p.concentration, n, "concentration", true);

    for (std::size_t i = 0; i < n; ++i) {
        if (p.shapeIndex[i] < 0 || static_cast<std::size_t>(p.shapeIndex[i]) >= templates.size())
            throw std::invalid_argument(std::format(
                "Particle {} has Shape Index {}, but {} Shape Templates were given",
                i, p.shapeIndex[i], templates.size()));
        const double normSquared = double{p.qw[i]} * p.qw[i] + double{p.qx[i]} * p.qx[i] +
                                   double{p.qy[i]} * p.qy[i] + double{p.qz[i]} * p.qz[i];
        if (!(normSquared > 0) || !std::isfinite(normSquared))
            throw std::invalid_argument(std::format(
                "Particle {} has Orientation ({}, {}, {}, {}), which cannot be normalized",
                i, p.qw[i], p.qx[i], p.qy[i], p.qz[i]));
    }
}

}  // namespace detail
}  // namespace

template <std::floating_point T>
PolyData<T>::PolyData(std::filesystem::path outputFolder, std::string filePrefix,
                      FreshStart start, Encoding encoding)
    : series(std::move(outputFolder), std::move(filePrefix), "vtp", start), encoding(encoding)
{
}

template <std::floating_point T>
PolyData<T>::PolyData(std::filesystem::path outputFolder, std::string filePrefix,
                      Resume resume, Encoding encoding)
    : series(std::move(outputFolder), std::move(filePrefix), "vtp", resume), encoding(encoding)
{
}

template <std::floating_point T>
auto PolyData<T>::pvdPath() const -> std::filesystem::path
{
    return series.pvdPath();
}

template <std::floating_point T>
auto PolyData<T>::writeSnapshot(double time,
                                std::span<const ShapeTemplate<T>> templates,
                                const Particles<T>& particles) -> std::filesystem::path
{
    detail::validate(templates, particles);
    const std::size_t n = particles.x.size();

    std::vector<T> points;
    std::vector<std::int64_t> connectivity;
    std::vector<std::int64_t> offsets;
    std::vector<std::int64_t> particleIds;
    std::int64_t firstVertex = 0;
    for (std::size_t p = 0; p < n; ++p) {
        const auto& shape = templates[static_cast<std::size_t>(particles.shapeIndex[p])];
        const detail::Quaternion q = detail::normalized(
            {particles.qw[p], particles.qx[p], particles.qy[p], particles.qz[p]});
        const double scale = particles.scale.empty() ? 1.0 : particles.scale[p];
        for (std::size_t v = 0; v < shape.x.size(); ++v) {
            const detail::Vec3 r = detail::rotate(
                q, {scale * shape.x[v], scale * shape.y[v], scale * shape.z[v]});
            points.push_back(static_cast<T>(particles.x[p] + r.x));
            points.push_back(static_cast<T>(particles.y[p] + r.y));
            points.push_back(static_cast<T>(particles.z[p] + r.z));
        }
        for (const std::int64_t c : shape.conn) connectivity.push_back(firstVertex + c);
        for (std::size_t f = 0; f < shape.conn.size() / 3; ++f) {
            offsets.push_back((offsets.empty() ? 0 : offsets.back()) + 3);
            particleIds.push_back(static_cast<std::int64_t>(p));
        }
        firstVertex += static_cast<std::int64_t>(shape.x.size());
    }

    const std::size_t pointCount = points.size() / 3;
    const std::size_t faceCount = offsets.size();
    const std::vector<T> unitScale(particles.scale.empty() ? n : 0, T{1});
    const std::span<const T> scale =
        particles.scale.empty() ? std::span<const T>(unitScale) : particles.scale;

    SnapshotXml<T> piece("PolyData", encoding);
    {
        const auto& owner = particleIds;
        const auto& p = particles;
        piece.text(std::format(
            "    <Piece NumberOfPoints=\"{}\" NumberOfVerts=\"0\" NumberOfLines=\"0\" "
            "NumberOfStrips=\"0\" NumberOfPolys=\"{}\">\n",
            pointCount, faceCount));
        piece.text("      <CellData>\n");
        piece.array({"ShapeIndex", 1, detail::perFace(owner, {p.shapeIndex})});
        piece.array({"Scale", 1, detail::perFace(owner, {scale})});
        piece.array({"Position", 3, detail::perFace(owner, {p.x, p.y, p.z})});
        piece.array({"Orientation", 4, detail::perFace(owner, {p.qw, p.qx, p.qy, p.qz})});
        piece.array({"Velocity", 3, detail::perFace(owner, {p.vx, p.vy, p.vz})});
        piece.array({"AngularVelocity", 3, detail::perFace(owner, {p.wx, p.wy, p.wz})});
        if (!p.temperature.empty())
            piece.array({"Temperature", 1, detail::perFace(owner, {p.temperature})});
        if (!p.concentration.empty())
            piece.array({"Concentration", 1, detail::perFace(owner, {p.concentration})});
        piece.array({"ParticleId", 1, std::move(particleIds)});
        piece.text("      </CellData>\n      <Points>\n");
        piece.array({"", 3, std::move(points)});
        piece.text("      </Points>\n      <Polys>\n");
        piece.array({"connectivity", 1, std::move(connectivity)});
        piece.array({"offsets", 1, std::move(offsets)});
        piece.text("      </Polys>\n    </Piece>\n");
    }
    return series.write(time, piece.document());
}

template class PolyData<float>;
template class PolyData<double>;
