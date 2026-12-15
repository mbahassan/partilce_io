# Each file type gets its own .pvd index

A run can write a **Particle** **Time Series** (`.vtp`) and a **Mesh** **Time Series** (`.vtu`) into one folder with the same prefix. If both writers named their index `<prefix>.pvd`, each would overwrite the other's: ParaView would lose whichever **Time Series** wrote first, **Resume** would throw because the index lists the other type's files, and a **Fresh Start** of one would delete the other's index. So the index is named after the file type it lists, `<prefix>.vtp.pvd` or `<prefix>.vtu.pvd`, and no writer ever touches a file the other owns. A throwaway prototype comparing four rules across five scenarios settled this; only this rule and a shared index kept every **Snapshot** visible in all of them.

## Considered Options

- **One `<prefix>.pvd` for both**: breaks in every scenario where the prefix is shared.
- **Refuse a prefix already used by the other file type**: two writers created before either writes both pass the check, and a restart of a run that already shares a prefix is refused outright.
- **One shared `<prefix>.pvd` with a part per file type**: also works, and ParaView opens one item instead of two, but both writers must read and rewrite one file, so writers in separate processes can lose each other's rows.

## Consequences

- The particle index moves from `<prefix>.pvd` (spec #1) to `<prefix>.vtp.pvd`. A **Resume** of particle output written before this change finds no `<prefix>.vtp.pvd`, treats the **Time Series** as empty and deletes that run's `.vtp` **Snapshots**. Rename the old `<prefix>.pvd` to `<prefix>.vtp.pvd` before resuming such a run.
