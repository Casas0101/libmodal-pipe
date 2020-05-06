
cmake_minimum_required(VERSION 2.8.11)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)


set(CMAKE_C_FLAGS "-g -std=gnu99 -Wall -Wextra -Wuninitialized \
    -Wunused-variable -Wdouble-promotion -Wmissing-prototypes \
    -Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_C_FLAGS}")

SET(CMAKE_EXE_LINKER_FLAGS  "${CMAKE_EXE_LINKER_FLAGS} -g")

set(default_build_type "Release")
if (NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "${default_build_type}")
endif()

message("build type: ${CMAKE_BUILD_TYPE}")

file(GLOB all_src_files "server/src/*.c")
add_executable(voxl-hello-server ${all_src_files})


include_directories(
    server/include
)

target_link_libraries(voxl-hello-server
    pthread
    m
)
