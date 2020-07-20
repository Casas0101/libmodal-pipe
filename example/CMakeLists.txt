cmake_minimum_required(VERSION 3.3)

# client
set(CLIENTNAME modal-hello-client)
add_executable(${CLIENTNAME} client/modal-hello-client.c)
target_link_libraries(${CLIENTNAME} LINK_PUBLIC modal_pipe)

# server
set(SERVERNAME modal-hello-server)
file(GLOB all_src_files "server/*.c")
add_executable(${SERVERNAME} ${all_src_files})
target_link_libraries(${SERVERNAME} LINK_PUBLIC modal_pipe)

# sink
set(SINKNAME modal-hello-sink)
add_executable(${SINKNAME} sink/modal-hello-sink.c)
target_link_libraries(${SINKNAME} LINK_PUBLIC modal_pipe)



install(
	TARGETS ${CLIENTNAME} ${SERVERNAME} ${SINKNAME}
	LIBRARY			DESTINATION /usr/lib
	RUNTIME			DESTINATION /usr/bin
	PUBLIC_HEADER	DESTINATION /usr/include
)