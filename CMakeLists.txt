cmake_minimum_required(VERSION 3.3)
project(voxl_pipe)

set(CMAKE_C_FLAGS "-std=gnu99 -Wall -Wextra -Wuninitialized \
	-Wunused-variable -Wdouble-promotion -Wmissing-prototypes \
	-Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_C_FLAGS}")

add_subdirectory (library)
add_subdirectory (examples)
