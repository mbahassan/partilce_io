add_subdirectory(abstract)
add_subdirectory(polyData)
add_subdirectory(unstructuredGrid)

set(LIB_NAME Vtk)

add_library(${LIB_NAME} INTERFACE)

target_link_libraries(${LIB_NAME}
        INTERFACE
        PolyData
        UnstructuredGrid
)
