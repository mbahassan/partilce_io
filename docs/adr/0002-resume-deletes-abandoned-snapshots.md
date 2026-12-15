# Resume deletes Snapshots taken after the restart time

When a simulation restarts from a checkpoint at time `t`, the output folder still holds **Snapshots** from the abandoned run after `t`. On **Resume** the writer keeps `.pvd` entries with time ≤ `t`, deletes the `.vtp` files of every later entry, and continues numbering after the last kept **Snapshot**. Leaving the abandoned files in place would let them sit next to new files from a different trajectory, or be overwritten one by one as numbering catches up, so the folder would quietly mix two runs.

Because this deletes data, the start mode (**Fresh Start** or **Resume**) is a required argument with no default: the caller always chooses it on purpose.

## Considered Options

- **Keep abandoned files, only trim the `.pvd`**: rejected because orphaned `.vtp` files with plausible names are easily mistaken for valid output, and later **Snapshots** would overwrite them out of order.
- **Move abandoned files to a backup folder**: rejected as extra policy (naming, cleanup) for files that by definition belong to a discarded trajectory.
