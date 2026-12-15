set(LIB_NAME UnstructuredGrid)

set(SOURCES UnstructuredGrid.cpp)
set(MODULES_INTERFACE UnstructuredGrid.ixx)

add_library(${LIB_NAME})

target_sources(${LIB_NAME}
        PRIVATE
        ${SOURCES}
        PUBLIC
        FILE_SET CXX_MODULES
        FILES
        ${MODULES_INTERFACE}
)

target_link_libraries(${LIB_NAME}
        PUBLIC
        BaseVtk)