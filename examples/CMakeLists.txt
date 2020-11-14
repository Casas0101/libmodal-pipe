cmake_minimum_required(VERSION 3.3)

# client
set(CLIENTNAME modal-hello-client)
add_executable(${CLIENTNAME} modal-hello-client.c)
target_link_libraries(${CLIENTNAME} LINK_PUBLIC modal_pipe)

# server
set(SERVERNAME modal-hello-server)
add_executable(${SERVERNAME} modal-hello-server.c)
target_link_libraries(${SERVERNAME} LINK_PUBLIC modal_pipe)

# sink
set(SINKNAME modal-hello-sink)
add_executable(${SINKNAME} modal-hello-sink.c)
target_link_libraries(${SINKNAME} LINK_PUBLIC modal_pipe)



# for VOXL, install 64-bit libraries to lib64, 32-bit libs go in /usr/lib
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^aarch64")
	set(LIB_INSTALL_DIR /usr/lib64)
else()
	set(LIB_INSTALL_DIR /usr/lib)
endif()

# make sre everything is installed where we want
install(
	TARGETS ${CLIENTNAME} ${SERVERNAME} ${SINKNAME}
	LIBRARY			DESTINATION ${LIB_INSTALL_DIR}
	RUNTIME			DESTINATION /usr/bin
	PUBLIC_HEADER	DESTINATION /usr/include
)