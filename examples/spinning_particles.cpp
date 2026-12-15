// Example: write a Time Series of spinning, drifting particles for ParaView.
//
// A 4 x 4 grid of particles, alternating cubes and tetrahedra, each with its
// own Scale, Velocity and Angular Velocity. Temperature rises with height and
// Concentration oscillates over time. Every 10th step is written as a Snapshot.
//
//   ./spinning_particles [output-folder] [--resume <time>]
//
// Then open <output-folder>/particles.pvd in ParaView, press Apply, colour by
// Temperature (or any other cell array) and press Play.

#include <particle_vtp/writer.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <print>
#include <string_view>
#include <vector>

namespace {

namespace vtp = particle_vtp;

// --- Shape Templates: body-frame vertices measured from the center of mass ---

// A unit cube: 8 vertices, 12 triangular Faces (two per side), outward-facing.
struct Cube {
    std::array<double, 8> x{-0.5, 0.5, 0.5, -0.5, -0.5, 0.5, 0.5, -0.5};
    std::array<double, 8> y{-0.5, -0.5, 0.5, 0.5, -0.5, -0.5, 0.5, 0.5};
    std::array<double, 8> z{-0.5, -0.5, -0.5, -0.5, 0.5, 0.5, 0.5, 0.5};
    std::array<std::int64_t, 36> conn{
        0, 2, 1, 0, 3, 2,  // bottom (z = -0.5)
        4, 5, 6, 4, 6, 7,  // top    (z = +0.5)
        0, 1, 5, 0, 5, 4,  // front  (y = -0.5)
        2, 3, 7, 2, 7, 6,  // back   (y = +0.5)
        1, 2, 6, 1, 6, 5,  // right  (x = +0.5)
        3, 0, 4, 3, 4, 7,  // left   (x = -0.5)
    };
    vtp::ShapeTemplate<double> view() const { return {x, y, z, conn}; }
};

// A regular tetrahedron centred on its center of mass.
struct Tetrahedron {
    std::array<double, 4> x{0.5, 0.5, -0.5, -0.5};
    std::array<double, 4> y{0.5, -0.5, 0.5, -0.5};
    std::array<double, 4> z{0.5, -0.5, -0.5, 0.5};
    std::array<std::int64_t, 12> conn{0, 1, 2, 0, 3, 1, 0, 2, 3, 1, 3, 2};
    vtp::ShapeTemplate<double> view() const { return {x, y, z, conn}; }
};

// --- Particle state, stored as separate component arrays (structure of arrays) ---

struct State {
    std::vector<double> x, y, z;
    std::vector<double> qw, qx, qy, qz;
    std::vector<double> vx, vy, vz;
    std::vector<double> wx, wy, wz;
    std::vector<std::int64_t> shape_index;
    std::vector<double> scale, temperature, concentration;

    vtp::Particles<double> view() const {
        return {.x = x, .y = y, .z = z,
                .qw = qw, .qx = qx, .qy = qy, .qz = qz,
                .vx = vx, .vy = vy, .vz = vz,
                .wx = wx, .wy = wy, .wz = wz,
                .shape_index = shape_index,
                .scale = scale,
                .temperature = temperature,
                .concentration = concentration};
    }
};

State initial_state() {
    State s;
    constexpr int side = 4;
    for (int i = 0; i < side; ++i) {
        for (int j = 0; j < side; ++j) {
            const int n = i * side + j;
            s.x.push_back(2.0 * i);
            s.y.push_back(2.0 * j);
            s.z.push_back(0.0);
            s.qw.push_back(1.0);  // start unrotated
            s.qx.push_back(0.0);
            s.qy.push_back(0.0);
            s.qz.push_back(0.0);
            s.vx.push_back(0.0);
            s.vy.push_back(0.0);
            s.vz.push_back(0.2 + 0.05 * n);  // drift upwards at different speeds
            s.wx.push_back(0.3 * (i + 1));   // spin about a different axis each
            s.wy.push_back(0.2 * (j + 1));
            s.wz.push_back(0.5);
            s.shape_index.push_back(n % 2);  // 0 = cube, 1 = tetrahedron
            s.scale.push_back(0.6 + 0.1 * ((i + j) % 4));
            s.temperature.push_back(300.0);
            s.concentration.push_back(0.0);
        }
    }
    return s;
}

// Advances every particle by dt: move by Velocity, rotate by Angular Velocity
// (dq/dt = ½ ω ⊗ q, with ω in the world frame), update the scalar fields.
void step(State& s, double time, double dt) {
    for (std::size_t p = 0; p < s.x.size(); ++p) {
        s.x[p] += s.vx[p] * dt;
        s.y[p] += s.vy[p] * dt;
        s.z[p] += s.vz[p] * dt;

        const double w = s.qw[p], qx = s.qx[p], qy = s.qy[p], qz = s.qz[p];
        const double ox = s.wx[p], oy = s.wy[p], oz = s.wz[p];
        s.qw[p] += 0.5 * dt * (-ox * qx - oy * qy - oz * qz);
        s.qx[p] += 0.5 * dt * (ox * w + oy * qz - oz * qy);
        s.qy[p] += 0.5 * dt * (oy * w + oz * qx - ox * qz);
        s.qz[p] += 0.5 * dt * (oz * w + ox * qy - oy * qx);
        // No need to renormalize: the writer normalizes each quaternion itself.

        s.temperature[p] = 300.0 + 20.0 * s.z[p];
        s.concentration[p] = 0.5 + 0.5 * std::sin(time + 0.4 * static_cast<double>(p));
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path folder = "spinning_particles_output";
    double resume_time = -1.0;
    bool resume = false;
    for (int a = 1; a < argc; ++a) {
        const std::string_view arg = argv[a];
        if (arg == "--resume" && a + 1 < argc) {
            resume = true;
            resume_time = std::atof(argv[++a]);
        } else {
            folder = arg;
        }
    }

    try {
        const Cube cube;
        const Tetrahedron tetrahedron;
        // Shape Index 0 picks the cube, 1 the tetrahedron.
        const std::array templates{cube.view(), tetrahedron.view()};

        // The start mode is required: start a new Time Series, or continue one.
        vtp::Writer<double> writer =
            resume ? vtp::Writer<double>(folder, "particles", vtp::Resume(resume_time))
                   : vtp::Writer<double>(folder, "particles", vtp::fresh_start);

        // A real simulation would restore its state from a checkpoint when
        // resuming; this example just replays from the start and skips
        // Snapshots up to the restart time.
        State state = initial_state();
        constexpr double dt = 0.01;
        constexpr int steps = 1000;
        constexpr int output_every = 10;
        int written = 0;
        for (int n = 0; n <= steps; ++n) {
            const double time = n * dt;
            if (n % output_every == 0 && !(resume && time <= resume_time)) {
                writer.write_snapshot(time, templates, state.view());
                ++written;
            }
            step(state, time, dt);
        }

        std::println("Wrote {} Snapshots of {} particles.", written, state.x.size());
        std::println("Open {} in ParaView.", writer.pvd_path().string());
    } catch (const std::exception& error) {
        std::println(stderr, "error: {}", error.what());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
