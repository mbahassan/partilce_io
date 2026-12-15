add_subdirectory(file)
add_subdirectory(text)
add_subdirectory(vtk)

set( LIB_NAME IO)
set( SOURCES
		io.cpp
)

set( MODULES_INTERFACE
		io.ixx
)

add_library( ${LIB_NAME})
target_sources(${LIB_NAME} PRIVATE
		${SOURCES}
		PUBLIC
		FILE_SET CXX_MODULES
		FILES
		${MODULES_INTERFACE}
)

target_link_libraries( ${LIB_NAME}
		PUBLIC
		Text
		Vtk
)

