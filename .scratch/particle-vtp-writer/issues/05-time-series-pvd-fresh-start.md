# 05: Time Series: naming, .pvd and Fresh Start

**What to build:** A simulation author can write a whole **Time Series** and open it in ParaView as an animation at any point, even mid-run or after a crash. **Snapshots** are named `<prefix>_<NNNNNN>.vtp`, the output folder is created when missing, and `<prefix>.pvd` is rewritten after every **Snapshot** with each **Snapshot**'s simulation time. Creating a writer requires an explicit start mode; this ticket implements **Fresh Start**. See ADR-0002 for why the mode has no default.

**Blocked by:** 01 (Tracer bullet: one Snapshot, end to end)

**Status:** done

- [x] The writer constructor takes a required start mode with no default value
- [x] **Snapshots** are numbered from `000000` with a 6-digit counter
- [x] The output folder and any missing parents are created
- [x] After every `write_snapshot`, `<prefix>.pvd` lists every **Snapshot** so far with its time and a relative file path
- [x] **Fresh Start** removes an existing `<prefix>.pvd` and `<prefix>_<NNNNNN>.vtp` files, and leaves other files in the folder untouched
- [x] The test-only reader parses `.pvd` files into (time, file) entries
