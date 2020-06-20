cmake_minimum_required(VERSION 3.3)

# client
set(CLIENTNAME voxl-hello-client)
add_executable(${CLIENTNAME} client/voxl-hello-client.c)
target_link_libraries(${CLIENTNAME} LINK_PUBLIC voxl_pipe)

# server
set(SERVERNAME voxl-hello-server)
file(GLOB all_src_files "server/*.c")
add_executable(${SERVERNAME} ${all_src_files})
target_link_libraries(${SERVERNAME} LINK_PUBLIC voxl_pipe)

# sink
set(SINKNAME voxl-hello-sink)
add_executable(${SINKNAME} sink/voxl-hello-sink.c)
target_link_libraries(${SINKNAME} LINK_PUBLIC voxl_pipe)



install(
	TARGETS ${CLIENTNAME} ${SERVERNAME} ${SINKNAME}
	LIBRARY			DESTINATION /usr/lib
	RUNTIME			DESTINATION /usr/bin
	PUBLIC_HEADER	DESTINATION /usr/include
)