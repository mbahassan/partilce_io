set(LIB_NAME Vtk)

set(SOURCES
        Vtk.cpp
)
set(HEADERS
        Vtk.h
)

add_library(${LIB_NAME} SHARED ${SOURCES})

target_sources(${LIB_NAME}
        PRIVATE
        ${SOURCES}
        PUBLIC
        FILE_SET HEADERS
        FILES
        ${HEADERS}
)

target_link_libraries(${LIB_NAME}
        PUBLIC
        PolyData
        UnstructuredGrid
)
add_subdirectory(abstract)
add_subdirectory(polyData)
add_subdirectory(unstructuredGrid)
