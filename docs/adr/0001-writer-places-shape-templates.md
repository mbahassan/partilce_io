# The writer places Shape Templates, not the simulation

Each **Particle** is drawn as a triangulated surface, so somebody has to turn a body-frame **Shape Template** into world-space vertices. We decided the writer does it: the simulation passes only per-**Particle** state (**Position**, **Orientation**, **Scale**, **Shape Index**) plus the **Shape Templates** for the **Snapshot**, and the writer computes `Position + rotate(Orientation, Scale × vertex)` for every vertex. This keeps the simulation's side of the interface down to the state it already tracks, and keeps the placement maths in one tested place instead of in every caller.

## Considered Options

- **Simulation passes world-space vertices and `CONN`**: the writer would just copy them out. Rejected because every caller would reimplement quaternion rotation and template instancing, and the per-**Particle** state would no longer be the single input.
- **One vertex per Particle, drawn as glyphs in ParaView**: no surface geometry in the file at all. Rejected because the particles are non-spherical and must appear with their true shape without extra ParaView setup.

## Consequences

- **Shape Templates** are passed with every `write_snapshot` call, so a template can change between **Snapshots** without the writer holding stale shape state.
- Per-**Particle** values are copied onto every **Face** as cell data, alongside a `ParticleId` array, because the file no longer has one cell per **Particle**.
