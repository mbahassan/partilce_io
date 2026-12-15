# IO: every VTK writer, as one library. Simulations link IO::IO and include
# the writers' headers by name (<PolyData.h>, <UnstructuredGrid.h>).
# Plain headers and sources, never C++ modules (docs/adr/0003).
add_library(IO)
add_library(IO::IO ALIAS IO)

target_sources(IO
        PRIVATE
        vtk/abstract/BaseVtk.cpp
        vtk/polyData/PolyData.cpp
        vtk/unstructuredGrid/UnstructuredGrid.cpp
        PUBLIC
        FILE_SET HEADERS
        BASE_DIRS
        vtk/abstract
        vtk/polyData
        vtk/unstructuredGrid
        FILES
        vtk/abstract/BaseVtk.h
        vtk/polyData/PolyData.h
        vtk/unstructuredGrid/UnstructuredGrid.h
)

target_compile_features(IO PUBLIC cxx_std_23)
target_compile_options(IO PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Werror>)
