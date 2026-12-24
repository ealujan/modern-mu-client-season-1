# CrowdServer: the fake ConnectServer and GameServer of the crowd scene (README.md). It links the client's Network,
# Protocol and Crypto code through Game. POSIX sockets: Linux only.
if(NOT (UNIX AND NOT APPLE))
    message(FATAL_ERROR "MURET_CROWD_SERVER needs POSIX sockets: Linux only")
endif()
add_executable(CrowdServer CrowdServer.cpp)
target_link_libraries(CrowdServer PRIVATE Game)
mu_set_warnings(CrowdServer)
