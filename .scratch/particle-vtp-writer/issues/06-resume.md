# 06: Resume

**What to build:** A simulation author restarting from a checkpoint at time `t` can **Resume** the existing **Time Series**. The writer keeps every **Snapshot** with time ≤ `t`, removes later entries from the `.pvd`, deletes their `.vtp` files, and continues numbering after the last kept **Snapshot**. See ADR-0002.

**Blocked by:** 05 (Time Series: naming, .pvd and Fresh Start)

**Status:** done

- [x] **Resume** takes the restart time as part of the start mode
- [x] `.pvd` entries with time ≤ `t` are kept; later entries are removed and their `.vtp` files deleted
- [x] The next `write_snapshot` uses the number after the last kept **Snapshot**, and the `.pvd` then lists kept plus new **Snapshots** in order
- [x] A missing `.pvd` is treated as an empty **Time Series**, so numbering starts from `000000`
- [x] Files that don't belong to this prefix's **Time Series** are untouched
