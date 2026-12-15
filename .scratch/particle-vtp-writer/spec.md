# Spec: Particle VTP Writer

Status: ready-for-agent

## Problem Statement

A simulation of non-spherical **Particles** tracks, for every **Particle**, its **Position** (center of mass `x, y, z`), **Orientation** (unit quaternion), **Velocity**, **Angular Velocity**, and optionally **Temperature** (`T`) and **Concentration** (`C`). The simulation author wants to look at these results in ParaView, with every **Particle** drawn in its true shape, rotated and placed correctly, and coloured by any of its values, and wants to play the whole run back as an animation. Today there is no way to get this state out of the simulation into a format ParaView reads. Pulling in the full VTK library for this is too heavy, and writing `.vtp` XML by hand in every simulation risks wrong geometry, corrupt files and output from restarted runs mixed together.

## Solution

A small C++23 library that depends only on the standard library and turns per-**Particle** state into a **Time Series** of VTK PolyData files. The simulation creates one writer per **Time Series** and calls it once per output time. On each call the writer takes the **Shape Templates** for that **Snapshot**, draws every **Particle** by scaling, rotating and moving its **Shape Template**, and writes one `.vtp` file. Every per-**Particle** value is copied onto each **Face** of that particle's surface. The writer then rewrites the `.pvd` index so ParaView can open the run as a time series at any point, even after a crash. A restarted simulation can **Resume** an existing **Time Series** cleanly, or begin with a **Fresh Start**.

## User Stories

1. As a simulation author, I want to write all **Particles** at one simulation time as a single `.vtp` file, so that I can open a **Snapshot** in ParaView.
2. As a simulation author, I want each **Particle** drawn as its true triangulated surface, so that I can see non-spherical shapes as they are.
3. As a simulation author, I want to describe each shape once as a **Shape Template** in body-frame coordinates measured from the center of mass, so that I don't have to compute world-space vertices myself.
4. As a simulation author, I want the writer to rotate each **Shape Template** by the **Particle**'s **Orientation** and move it to its **Position**, so that every **Particle** appears where and how it actually is.
5. As a simulation author, I want to pass **Orientation** as a quaternion `(w, x, y, z)`, so that I can use the representation my simulation already keeps.
6. As a simulation author, I want quaternions that have drifted slightly from unit length to be normalized automatically, so that rounding error doesn't distort the drawn shapes.
7. As a simulation author, I want a zero-length quaternion to be reported as an error, so that a corrupted **Orientation** is never silently drawn.
8. As a simulation author, I want to use several **Shape Templates** in one **Snapshot** and pick one per **Particle** with a **Shape Index**, so that I can mix shapes in one simulation.
9. As a simulation author with only one shape, I want to set every **Shape Index** to 0, so that the single-shape case needs nothing special.
10. As a simulation author, I want to give each **Particle** an optional **Scale**, so that particles of one shape can have different sizes.
11. As a simulation author, I want **Scale** to default to 1 when I don't give it, so that equal-sized particles need no extra array.
12. As a simulation author, I want to pass new **Shape Templates** with every **Snapshot**, so that shapes can change between **Snapshots** (for example when particles break apart).
13. As a simulation author, I want to give **Shape Templates** as vertices plus a flat `CONN` list of three indices per **Face**, so that the input matches how I already store triangulated surfaces.
14. As a simulation author, I want to pass every quantity as separate per-component arrays (`x, y, z`, `vx, vy, vz`, `wx, wy, wz`, and so on), so that I can hand over my structure-of-arrays data directly.
15. As a simulation author, I want the writer to read my arrays through non-copying views, so that writing a **Snapshot** of millions of **Particles** costs no extra memory.
16. As a simulation author, I want **Velocity** and **Angular Velocity** written as 3-component arrays, so that ParaView can show them as vectors.
17. As a simulation author, I want **Orientation** written as a 4-component array, so that I can inspect or post-process it in ParaView.
18. As a simulation author, I want **Temperature** to be optional, so that runs without heat transfer don't have to make up values.
19. As a simulation author, I want **Concentration** to be optional and handled the same way as **Temperature**, so that I can show it whenever my simulation tracks it.
20. As a simulation author, I want arrays I don't provide to be left out of the file entirely, so that ParaView never shows meaningless placeholder data.
21. As a ParaView user, I want every **Face** to carry its **Particle**'s values as cell data, so that I can colour whole particles by **Temperature**, **Concentration**, speed and so on.
22. As a ParaView user, I want a `ParticleId` array on every **Face**, so that I can select, threshold or track individual **Particles**.
23. As a ParaView user, I want `ShapeIndex`, `Scale` and `Position` on every **Face**, so that I can filter by shape or size and see the center of mass of any selected face.
24. As a simulation author, I want to create the writer with a fixed number type (`float` or `double`), so that values reach the file exactly as computed, without conversion.
25. As a simulation author, I want an error if my arrays or **Shape Templates** don't match the writer's number type, so that precision is never lost silently.
26. As a simulation author, I want the numbers stored as raw binary after the XML by default, so that files are small and fast to write and read.
27. As a developer debugging the writer, I want an option to write the numbers as readable ASCII, so that I can open a **Snapshot** in a text editor and check its values.
28. As a simulation author, I want **Snapshot** files named `<prefix>_<NNNNNN>.vtp` with a 6-digit counter, so that they sort correctly and are easy to find.
29. As a simulation author, I want to choose the output folder and the prefix, so that several runs or several particle sets can share one project folder.
30. As a simulation author, I want the output folder (and any missing parent folders) created automatically, so that a first run doesn't fail on a missing folder.
31. As a ParaView user, I want a `<prefix>.pvd` file listing every **Snapshot** with its simulation time, so that I can open the whole **Time Series** in one step and play it as an animation.
32. As a simulation author, I want the `.pvd` rewritten after every **Snapshot**, so that a crashed or still-running simulation always has a usable **Time Series**.
33. As a simulation author, I want to choose **Fresh Start** or **Resume** explicitly every time I create a writer, so that I never wipe a long run's output or mix two runs by accident.
34. As a simulation author starting a new run, I want **Fresh Start** to replace any existing **Time Series** with the same prefix in the folder, so that old output never mixes with the new run.
35. As a simulation author restarting from a checkpoint at time `t`, I want **Resume** to keep every **Snapshot** with time ≤ `t`, so that the earlier valid output stays part of the **Time Series**.
36. As a simulation author resuming at time `t`, I want **Snapshots** after `t` removed from the `.pvd` and their `.vtp` files deleted, so that output from the abandoned trajectory can't be mistaken for valid output.
37. As a simulation author resuming, I want numbering to continue after the last kept **Snapshot**, so that file names stay in order with no gaps or collisions.
38. As a simulation author, I want an exception if array lengths don't match the number of **Particles**, so that bad input is caught at once.
39. As a simulation author, I want an exception if a **Shape Index** points past the given **Shape Templates**, or a `CONN` index points past a template's vertices, so that broken geometry is never written.
40. As a simulation author, I want every check done before any file is opened, so that a rejected **Snapshot** never leaves a half-written file or a `.pvd` entry behind.
41. As a simulation author, I want to build the library with CMake and no outside dependencies, so that it drops into any HPC or cluster build.
42. As a simulation author, I want a **Snapshot** with zero **Particles** to produce a valid, empty `.vtp`, so that runs where particles appear later don't need special handling.

## Implementation Decisions

- **One deep module: the writer.** A single public writer type, templated on the number type (`float` or `double`), owns one **Time Series**. Its constructor takes the output folder, the file prefix, a required start mode (**Fresh Start** or **Resume**, with no default; **Resume** also takes the restart time) and the encoding (raw binary appended after the XML by default, ASCII as an option). Its one operation is writing a **Snapshot**: it takes the simulation time, the **Shape Templates** for this **Snapshot** and the particle data.
- **Particle data shape.** A plain aggregate of read-only spans, one value per **Particle**. Required: Position `x, y, z`; Orientation `qw, qx, qy, qz`; Velocity `vx, vy, vz`; Angular Velocity `wx, wy, wz`; Shape Index (integers). Optional (empty span means "not given"): Scale, Temperature `T`, Concentration `C`. Every given span must have the same length as `x`.
- **Shape Template shape.** A plain aggregate of read-only spans: body-frame vertex coordinates measured from the center of mass, plus a flat `CONN` list of three vertex indices per **Face**. **Shape Templates** are passed as a sequence, and a **Particle**'s **Shape Index** selects from it. The writer keeps no template state between **Snapshots** (ADR-0001).
- **Placement.** Each world vertex is `Position + rotate(normalize(q), Scale × template vertex)`. Normalization is silent. A zero-length quaternion is an error.
- **Geometry in the file.** Each **Particle** contributes its own copy of its **Shape Template**'s vertices (points are not shared between **Particles**) and its **Faces** as triangle polys, with `CONN` shifted by the particle's first vertex. Connectivity and offsets follow the VTK PolyData layout.
- **Cell data.** Every **Face** carries its **Particle**'s `ParticleId`, `ShapeIndex`, `Scale` (always written, using 1 when not given), `Position` (3 components), `Orientation` (4), `Velocity` (3), `AngularVelocity` (3), and `Temperature` / `Concentration` only when given. Floating-point arrays use the writer's number type. Ids and indices use 64-bit integers.
- **Raw binary details.** Appended raw data, little-endian byte order and a `UInt64` header type, so files over 4 GiB stay valid.
- **Validation before I/O.** All checks (span lengths, **Shape Index** range, `CONN` range, zero quaternions) run before any file is opened. Failure throws an exception and leaves both the folder and the writer's **Time Series** state unchanged.
- **Atomic writes.** The `.vtp` and the `.pvd` are each written to a temporary file in the output folder and then renamed into place, so an I/O failure or crash never leaves a truncated file under the final name.
- **File naming.** `<prefix>_<NNNNNN>.vtp` (6-digit counter from 0) and `<prefix>.pvd`. The `.pvd` uses relative file references, so the folder can be moved as a whole.
- **Fresh Start.** On construction, removes the existing `<prefix>.pvd` and any `<prefix>_<NNNNNN>.vtp` files in the folder. Other files are left alone.
- **Resume.** On construction, reads the existing `<prefix>.pvd`, keeps entries with time ≤ the restart time, deletes the `.vtp` files of later entries, rewrites the `.pvd` and continues numbering after the last kept **Snapshot** (ADR-0002). A missing `.pvd` means an empty **Time Series**.
- **Build.** CMake, C++23, no outside dependencies in the library or the tests.

## Testing Decisions

- **One seam: the writer's public interface, checked through the files it produces.** Tests create a writer in a fresh temporary folder, write one or more **Snapshots** from small hand-made inputs, and then read the `.vtp` / `.pvd` files back and check their contents. No test reaches into the writer's internals, and there is no separate placement-maths seam: placement is checked through the vertices in the output.
- **What makes a good test here:** it describes behaviour a user would notice (where a vertex lands, which arrays are present, which files exist after a **Resume**) and would still pass after any internal refactor that keeps the output the same. Expected values are worked out by hand from simple cases: identity and 90° quaternions, unit-cube or tetrahedron templates, round-number positions.
- **Test-only reader.** A small XML reader, part of the tests only, parses `.vtp` files (both appended raw and ASCII encodings) into points, connectivity, offsets and named cell data arrays, and parses `.pvd` files into (time, file) entries. Both encodings are checked against the same expectations.
- **Behaviour to cover:** placement with rotation, Scale and Position; quaternion normalization and the zero-quaternion error; multiple **Shape Templates** and **Shape Index** selection; templates changing between **Snapshots**; every cell data array and its copying per **Face**; optional `T` / `C` present and absent; default **Scale**; `float` and `double` writers; empty **Snapshot**; file naming and counter; folder creation; `.pvd` contents after each **Snapshot**; **Fresh Start** clearing old output; **Resume** trimming, deleting and continuing numbering; every validation error leaving the folder unchanged.
- **Tooling.** Plain test programs registered with CTest. Each exits nonzero on failure. No test framework.
- **Prior art.** None; this is the first code in the repo.

## Out of Scope

- Reading `.vtp` files back as a library feature (the reader exists only inside the tests).
- Point (glyph) output with one vertex per **Particle**, and output of pre-positioned world-space surfaces (ADR-0001).
- General polygons; **Faces** are triangles only.
- Compressed (zlib) or base64-inline encodings.
- Multiple **Concentration** species.
- MPI-parallel output (`.pvtp`) and any multi-process coordination.
- Mixing `float` and `double` within one writer.
- Sharing vertices between **Particles** that use the same **Shape Template**.

## Further Notes

- Domain language follows `GLOSSARY.md`. Decisions follow `docs/adr/0001-writer-places-shape-templates.md` and `docs/adr/0002-resume-deletes-abandoned-snapshots.md`.
- Atomic writes, little-endian `UInt64` headers, 64-bit id types, relative `.pvd` paths and the exact file set removed by **Fresh Start** were not discussed explicitly. They are reasonable defaults that follow from the agreed requirements (no half-written **Snapshot**, a folder that can be moved, never mixing runs), and any of them can be changed without affecting the rest of the design.
