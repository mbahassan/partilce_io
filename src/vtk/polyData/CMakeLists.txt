set(LIB_NAME PolyData)

set(SOURCES PolyData.cpp)
set(HEADERS PolyData.h writeParticle.h)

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
        BaseVtk)