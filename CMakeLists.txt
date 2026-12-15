cmake_minimum_required(VERSION 3.28)
project(particle_vtp VERSION 0.1.0 LANGUAGES CXX)

add_library(particle_vtp INTERFACE)
add_library(particle_vtp::particle_vtp ALIAS particle_vtp)
target_include_directories(particle_vtp INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(particle_vtp INTERFACE cxx_std_23)

option(PARTICLE_VTP_BUILD_TESTS "Build the particle_vtp tests" ${PROJECT_IS_TOP_LEVEL})
if(PARTICLE_VTP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

option(PARTICLE_VTP_BUILD_EXAMPLES "Build the particle_vtp examples" ${PROJECT_IS_TOP_LEVEL})
if(PARTICLE_VTP_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
