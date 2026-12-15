set(LIB_NAME UnstructuredGrid)

set(SOURCES UnstructuredGrid.cpp)
set(HEADERS UnstructuredGrid.h)

add_library(${LIB_NAME})

target_sources(${LIB_NAME}
        PRIVATE
        ${SOURCES}
        PUBLIC
        FILE_SET HEADERS
        FILES
        ${HEADERS}
)

target_compile_features(${LIB_NAME} PUBLIC cxx_std_23)
target_compile_options(${LIB_NAME} PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Werror>)

target_link_libraries(${LIB_NAME}
        PUBLIC
        BaseVtk)
