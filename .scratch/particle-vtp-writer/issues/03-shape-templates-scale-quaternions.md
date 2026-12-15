# 03: Several Shape Templates, Scale and quaternion handling

**What to build:** A simulation author can mix shapes in one **Snapshot**. Each **Particle**'s **Shape Index** picks one of the **Shape Templates** passed with that call, and templates may differ from one **Snapshot** to the next. An optional per-**Particle** **Scale** resizes the template (1 when not given). Quaternions that are not unit length are normalized silently before rotating. A **Snapshot** with zero **Particles** produces a valid, empty `.vtp`. See ADR-0001.

**Blocked by:** 01 (Tracer bullet: one Snapshot, end to end)

**Status:** done

- [x] Each **Particle** is drawn with the **Shape Template** its **Shape Index** selects
- [x] Templates can change between two `write_snapshot` calls on the same writer, and each file reflects the templates passed with its call
- [x] Vertices are placed at `Position + rotate(normalize(q), Scale × vertex)`, with **Scale** defaulting to 1 when its span is empty
- [x] A quaternion scaled by a non-unit factor gives the same vertices as its normalized form
- [x] Zero **Particles** produce a valid `.vtp` with no points and no polys
