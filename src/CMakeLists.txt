add_subdirectory(vtk)

# The target simulations link against: every VTK writer.
set(LIB_NAME IO)

add_library(${LIB_NAME} INTERFACE)
add_library(IO::IO ALIAS ${LIB_NAME})

target_link_libraries(${LIB_NAME}
        INTERFACE
        Vtk
)
