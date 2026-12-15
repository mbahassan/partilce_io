# 04: All per-particle cell data

**What to build:** A ParaView user can colour, filter and inspect **Particles** by any of their values, because every **Face** carries its **Particle**'s full state as cell data. **Temperature** and **Concentration** appear only when the simulation provides them.

**Blocked by:** 01 (Tracer bullet: one Snapshot, end to end)

**Status:** done

- [x] Every **Face** carries `ShapeIndex`, `Scale` (always written, using 1 when not given), `Position` (3 components), `Orientation` (4), `Velocity` (3) and `AngularVelocity` (3), alongside `ParticleId`
- [x] `Temperature` and `Concentration` are written when their spans are given, and the arrays are left out of the file entirely when they are not
- [x] Each **Particle**'s values appear on exactly its own **Faces** (checked with at least two **Particles** using templates with different face counts)
- [x] Tests cover `T` and `C` present together, each alone, and both absent
