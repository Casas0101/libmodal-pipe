cmake_minimum_required(VERSION 3.22)
project(libmodal_pipe)


set(LIBNAME modal_pipe)

# James' standard list of cmake flags
set(CMAKE_C_FLAGS "-std=gnu99 -Wall -Wextra -Wuninitialized \
	-Wunused-variable -Wdouble-promotion -Wmissing-prototypes \
	-Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_C_FLAGS}")

set(CMAKE_CXX_FLAGS "-std=gnu++11 -Wall -Wextra -Wuninitialized \
	-Wunused-variable -Wdouble-promotion \
	-Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_CXX_FLAGS}")

set(CMAKE_CXX_FLAGS "-std=c++14 -O3 -Wno-unused-parameter -Wall -Wextra -Wuninitialized -Wno-attributes \
	-Wunused-variable -Wno-double-promotion -Wno-missing-field-initializers -Wno-maybe-uninitialized \
	-Wno-unused-function -g ${CMAKE_CXX_FLAGS}")

# for VOXL, install 64-bit libraries to lib64, 32-bit libs go in /usr/lib
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^aarch64")
	set(LIB_INSTALL_DIR /usr/lib64)
else()
	set(LIB_INSTALL_DIR /usr/lib)
endif()

if(PLATFORM MATCHES APQ8096)
	add_definitions(-DPLATFORM_APQ8096)
endif()

if(EN_ION_BUF)
	add_definitions(-DEN_ION_BUF)
    message(STATUS "EN_ION_BUF enabled")
endif()


# add lirbary subdirectory
add_subdirectory(library)

# Don't both with 32-bit examples
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm")
	message("skipping examples for arm32")
else()
	add_subdirectory(examples)
endif()

# Place all Python code in standard distribution directory
file(GLOB all_python_files python/*.py)
list(APPEND all_python_files ${CMAKE_BINARY_DIR}/python/pympa_types.py)
install(FILES ${all_python_files} DESTINATION /usr/local/lib/python3.6/dist-packages)
