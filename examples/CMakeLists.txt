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



install(
	TARGETS ${CLIENTNAME} ${SERVERNAME} ${SINKNAME}
	LIBRARY			DESTINATION /usr/lib
	RUNTIME			DESTINATION /usr/bin
	PUBLIC_HEADER	DESTINATION /usr/include
)