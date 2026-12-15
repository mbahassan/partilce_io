#pragma once

// Shared test inputs: a tetrahedron Shape Template and two Particles.

#include <particle_vtp/writer.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace test {

// Tolerance for comparing written coordinates of the given number type.
template <typename T>
constexpr double tolerance = sizeof(T) == 4 ? 1e-5 : 1e-12;

// A tetrahedron with one vertex at the center of mass and three on the axes.
template <typename T>
struct Tetrahedron {
    std::array<T, 4> x{0, 1, 0, 0};
    std::array<T, 4> y{0, 0, 1, 0};
    std::array<T, 4> z{0, 0, 0, 1};
    std::array<std::int64_t, 12> conn{0, 1, 2, 0, 1, 3, 0, 2, 3, 1, 2, 3};

    particle_vtp::ShapeTemplate<T> view() const { return {x, y, z, conn}; }
};

// Particle 0: at the origin, unrotated.
// Particle 1: at (10, 20, 30), rotated 90° about z.
template <typename T>
struct TwoParticles {
    static inline const T half_sqrt2 = static_cast<T>(std::sqrt(0.5));

    std::vector<T> x{0, 10}, y{0, 20}, z{0, 30};
    std::vector<T> qw{1, half_sqrt2}, qx{0, 0}, qy{0, 0}, qz{0, half_sqrt2};
    std::vector<T> vx{0, 0}, vy{0, 0}, vz{0, 0};
    std::vector<T> wx{0, 0}, wy{0, 0}, wz{0, 0};
    std::vector<std::int64_t> shape_index{0, 0};

    particle_vtp::Particles<T> view() const {
        return {x, y, z, qw, qx, qy, qz, vx, vy, vz, wx, wy, wz, shape_index};
    }
};

}  // namespace test
