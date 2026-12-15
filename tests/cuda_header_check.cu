// Build-only check (docs/adr/0003): code compiled by nvcc can include the
// writers and call them with host data copied from the device. Nothing here
// runs; the check passes when this file compiles.

#include <PolyData.h>
#include <UnstructuredGrid.h>

#include <span>
#include <vector>

__global__ void advance(float* x, int n)
{
    const int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n) x[i] += 1.0f;
}

// What a simulation's output step looks like: device → host, then write.
void writeFromDevice(const std::vector<float>& host,
                     std::span<const ShapeTemplate<float>> templates,
                     const Particles<float>& particles)
{
    float* device = nullptr;
    cudaMalloc(&device, host.size() * sizeof(float));
    advance<<<1, 32>>>(device, static_cast<int>(host.size()));
    cudaFree(device);

    PolyData<float> writer("out", "particles", freshStart, Encoding::Ascii);
    writer.writeSnapshot(0.0, templates, particles);
    PolyData<double> resumed("out", "particles", Resume(1.0));
    (void)resumed.pvdPath();
}

void writeMeshFromDevice(const Mesh<double>& mesh, std::span<const double> p, std::span<const double> u)
{
    UnstructuredGrid<double> writer("out", "mesh", freshStart);
    const std::vector fields{Field<double>::scalar("pressure", p),
                             Field<double>::vector("velocity", u, u, u)};
    writer.writeSnapshot(0.0, mesh, fields);
}
