# The Godot lab's fake ConnectServer and GameServer (labs/godot-mu/muret/FakeLorenciaServer.cpp, from its branch), which
# the SDL GPU spike's capture uses to take the client into Lorencia. POSIX sockets: Linux only.
if(UNIX AND NOT APPLE)
    add_executable(GodotMuFakeServer muret/FakeLorenciaServer.cpp)
    target_link_libraries(GodotMuFakeServer PRIVATE Game)
    mu_set_warnings(GodotMuFakeServer)
endif()
