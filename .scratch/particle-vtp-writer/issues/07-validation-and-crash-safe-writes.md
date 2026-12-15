# 07: Validation and crash-safe writes

**What to build:** A simulation author who passes bad input gets an exception straight away, and a rejected or interrupted **Snapshot** never leaves a broken file or a stray `.pvd` entry. Every check runs before any file is opened. Files are written to a temporary name and renamed into place.

**Blocked by:** 03 (Several Shape Templates, Scale and quaternion handling), 04 (All per-particle cell data), 05 (Time Series: naming, .pvd and Fresh Start)

**Status:** done

- [x] An exception is thrown when any given span's length differs from the number of **Particles**
- [x] An exception is thrown when a **Shape Index** points past the given **Shape Templates**, or a `CONN` index points past its template's vertices, or `CONN`'s length is not a multiple of 3
- [x] An exception is thrown for a zero-length quaternion
- [x] After any rejected call, the output folder's contents and the next **Snapshot** number are exactly as before
- [x] `.vtp` and `.pvd` files are written to a temporary file in the output folder and renamed into place, so no truncated file ever appears under a final name
