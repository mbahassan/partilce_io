# Writers are plain headers and sources, not C++ modules, because CUDA code calls them

The simulations that use this library run on the GPU. They copy their data from the device to the host and then pass the host data to the writers, and the code doing that is often compiled by `nvcc`. `nvcc` (tested with CUDA 13.4) cannot compile a file that says `import`, so a writer exported only as a module could not be called from a `.cu` file. Every writer is therefore a `.h` declaration plus a `.cpp` implementation, even though other code from the same origin uses C++ modules. Public headers use `#include`, never `import std;` or `import` of a module, so `nvcc` can read them. Writers take host data only and never touch device memory.

## Considered Options

- **C++ modules (`.ixx`)**, like the original `BaseVtk` and `UnstructuredGrid`: rejected because `nvcc` reports `identifier "import" is undefined`.
- **Module plus a header wrapper for CUDA callers**: rejected as two interfaces to maintain for one set of writers.
