add_executable(spinning_particles spinning_particles.cpp)
target_link_libraries(spinning_particles PRIVATE particle_vtp::particle_vtp)
set_target_properties(spinning_particles PROPERTIES CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
target_compile_options(spinning_particles PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Werror>)
