cmake_minimum_required(VERSION 3.28)
project(IO VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Writers are plain headers and sources, never C++ modules (docs/adr/0003).
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

add_subdirectory(src)

option(IO_BUILD_TESTS "Build the IO tests" ${PROJECT_IS_TOP_LEVEL})
if(IO_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

option(IO_BUILD_EXAMPLES "Build the IO examples" ${PROJECT_IS_TOP_LEVEL})
if(IO_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
