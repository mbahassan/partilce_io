# VTK Output

Writes simulation state to VTK files so it can be visualised: simulated **Particles** as PolyData (`.vtp`) and CFD meshes as UnstructuredGrid (`.vtu`).

## Language

**Particle**:
A single simulated body, described by its **Position**, **Orientation**, **Velocity**, **Angular Velocity** and **Temperature**.
_Avoid_: Body, grain, element

**Position**:
The location of a **Particle**'s center of mass, given by its x, y and z coordinates.
_Avoid_: Location, coordinates, point

**Orientation**:
The rotation of a **Particle** from its own body frame to the world frame, given as a unit quaternion (w, x, y, z).
_Avoid_: Rotation, attitude, angle

**Velocity**:
The linear velocity of a **Particle**'s center of mass.
_Avoid_: Speed, linear velocity

**Angular Velocity**:
The rate at which a **Particle** spins about its center of mass.
_Avoid_: Spin, omega, rotation rate

**Temperature**:
An optional scalar value per **Particle** (the `T` field).
_Avoid_: Heat, thermal state

**Concentration**:
An optional scalar value per **Particle** (the `C` field), handled the same way as **Temperature**.
_Avoid_: Density, fraction, amount

**Particle Id**:
The index of a **Particle** within a **Snapshot**, carried on every **Face** of its surface.
_Avoid_: Index, tag, label

## Geometry

**Shape Template**:
A triangulated surface in a **Particle**'s body frame, fixed within a **Snapshot** but free to change between **Snapshots**, with vertices measured from the center of mass. Each **Particle** is drawn by scaling its **Shape Template** by its **Scale**, rotating it by its **Orientation** and moving it to its **Position**.
_Avoid_: Mesh, model, geometry

**Shape Index**:
The number of the **Shape Template** a **Particle** is drawn with.
_Avoid_: Shape id, type, kind

**Scale**:
A per-**Particle** size factor applied to its **Shape Template**; 1 when not given.
_Avoid_: Size, radius, scaling

**Face**:
One triangle of a **Shape Template**, given as three vertex indices in `CONN`.
_Avoid_: Triangle, polygon, cell

## CFD Mesh

**Mesh**:
The points and **Cells** of a CFD domain at one **Snapshot**.
_Avoid_: Grid, geometry, domain

**Cell**:
One volume element of a **Mesh**, given by the indices of its corner points; a hexahedron with 8 corners.
_Avoid_: Element, voxel, Face

**Field**:
A named value carried by every **Cell** of a **Mesh**: a scalar, or a vector with x, y and z components.
_Avoid_: Variable, quantity, data

## Output

**Snapshot**:
The state at one simulation time, written as one VTK file: all **Particles** as a `.vtp`, or a CFD mesh as a `.vtu`.
_Avoid_: Frame, step, dump

**Time Series**:
The ordered set of **Snapshots** of one file type from one run, indexed by a `.pvd` file that records each **Snapshot**'s simulation time. Particles and a Mesh written in the same run form two **Time Series**.
_Avoid_: Animation, collection, history

**Fresh Start**:
Beginning a new **Time Series**, replacing any **Snapshots** already in the output folder.
_Avoid_: Overwrite, reset, new run

**Resume**:
Continuing an existing **Time Series** from a restart time, discarding every **Snapshot** taken after that time.
_Avoid_: Append, continue, restart
