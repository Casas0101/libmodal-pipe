cmake_minimum_required(VERSION 3.3)

# library
set(LIBNAME modal_pipe)
file(GLOB all_src_files src/*.c)
add_library(${LIBNAME} SHARED ${all_src_files})
target_link_libraries(${LIBNAME} pthread)
target_include_directories(${LIBNAME} PUBLIC include )
file(GLOB LIB_HEADERS include/*.h)
set_target_properties(${LIBNAME} PROPERTIES PUBLIC_HEADER "${LIB_HEADERS}")


install(
	TARGETS ${LIBNAME}
	LIBRARY         DESTINATION /usr/lib
	RUNTIME         DESTINATION /usr/bin
	PUBLIC_HEADER   DESTINATION /usr/include
)