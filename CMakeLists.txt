cmake_minimum_required(VERSION 3.22)
project(libmodal_pipe)


set(LIBNAME modal_pipe)


# Strawson's list of standard list of default gcc flags. Yes, I treat
# warnings as errors. Warnings exist to point out sloppy code and potential
# failure points for good reason. We do not approve of sloppy code.
set(CMAKE_C_FLAGS "-std=gnu99 -O3 -Werror -Wall -Wextra -Wuninitialized \
	-Wunused-variable -Wdouble-promotion -Wmissing-prototypes \
	-Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_C_FLAGS}")

set(CMAKE_CXX_FLAGS "-std=gnu++11 -O3 -Werror -Wall -Wextra -Wuninitialized \
	-Wunused-variable -Wdouble-promotion \
	-Wmissing-declarations -Werror=undef -Wno-unused-function ${CMAKE_CXX_FLAGS}")

# tell the linker not to worry about missing symbols in libraries
# core Modal AI libraries often have a lot of dependencies and this prevents
# higher level projects from needing to install so many dependencies at compile time
set(CMAKE_C_FLAGS   "-Wl,--unresolved-symbols=ignore-in-shared-libs ${CMAKE_C_FLAGS}")
set(CMAKE_CXX_FLAGS "-Wl,--unresolved-symbols=ignore-in-shared-libs ${CMAKE_CXX_FLAGS}")

# stop warnings from mavlink which addresses values in packed structs
if(NOT (CMAKE_SYSTEM_PROCESSOR MATCHES "^arm"))
	set(CMAKE_C_FLAGS   "-Wno-address-of-packed-member ${CMAKE_C_FLAGS}")
	set(CMAKE_CXX_FLAGS "-Wno-address-of-packed-member ${CMAKE_CXX_FLAGS}")
endif()


# ordering matters in this check since QRB5165 is a substring of QRB5165_2
if(PLATFORM STREQUAL QRB5165_2)
	message(STATUS "Building for platform QRB5165 2.X system images")
	add_definitions(-DPLATFORM_QRB5165_2)
elseif(PLATFORM STREQUAL QRB5165)
	message(STATUS "Building for platform QRB5165 1.X system images")
	add_definitions(-DPLATFORM_QRB5165)
endif()


# for VOXL, install 64-bit libraries to lib64, 32-bit libs go in /usr/lib
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^aarch64")
	set(LIB_INSTALL_DIR /usr/lib64)
else()
	set(LIB_INSTALL_DIR /usr/lib)
endif()


if(EN_ION_BUF)
	add_definitions(-DEN_ION_BUF)
	message(STATUS "INFO: building with ion buf support")
else()
	message(STATUS "INFO: building without ion buf support")
endif()

# add library subdirectory
add_subdirectory(library)

# Don't bother with 32-bit examples
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm")
	# ignore some warnings when building 32-bit applications for VOXL 2
	string(REPLACE "-Wmissing-declarations" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
	message("skipping examples for arm32")
else()
	message("skipping examples for non-arm32 target")
	add_subdirectory(examples)
endif()

# Place all Python code in standard distribution directory
file(GLOB all_python_files python/*.py)
list(APPEND all_python_files ${CMAKE_BINARY_DIR}/python/pympa_types.py)
install(FILES ${all_python_files} DESTINATION /usr/local/lib/python3.6/dist-packages)
