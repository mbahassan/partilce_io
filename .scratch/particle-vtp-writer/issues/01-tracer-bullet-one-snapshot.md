# 01: Tracer bullet: one Snapshot, end to end

**What to build:** The smallest complete path through the library. A simulation author can build the project with CMake (C++23, no outside dependencies), create a `Writer<T>` for an output folder and prefix, and call `write_snapshot` once with a single **Shape Template** and a handful of **Particles**. The result is one `.vtp` file in ASCII encoding that ParaView can open, with each **Particle**'s **Faces** placed by its **Position** and **Orientation**, and a `ParticleId` cell array. This ticket also sets up CTest and the test-only `.vtp` reader (ASCII only for now), which every later ticket builds on. See the spec at `.scratch/particle-vtp-writer/spec.md` and ADR-0001.

**Blocked by:** None (can start immediately)

**Status:** done

- [x] CMake project builds the library and its tests with C++23 and no outside dependencies; tests are plain programs registered with CTest that exit nonzero on failure
- [x] The writer takes the output folder, prefix and encoding, and accepts per-**Particle** data as read-only spans (Position `x, y, z`, Orientation `qw, qx, qy, qz`, Velocity, Angular Velocity, **Shape Index**) together with the **Shape Templates** for the call
- [x] Each **Particle** gets its own copy of its **Shape Template**'s vertices, placed at `Position + rotate(q, vertex)`, and its **Faces** written as triangle polys with `CONN` shifted to its own vertices
- [x] Every **Face** carries a `ParticleId` cell data value
- [x] A test-only reader parses an ASCII `.vtp` into points, connectivity, offsets and named cell data arrays
- [x] Tests check placement using a simple template with an identity quaternion and a 90° rotation, with expected vertices worked out by hand
