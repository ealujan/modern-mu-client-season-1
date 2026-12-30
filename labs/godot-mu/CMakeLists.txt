# The Godot lab (labs/godot-mu/README.md): the tools that feed the Godot project and record MuRet's own video. Not part
# of the client.

# Lorencia's terrain and objects, through the client's readers, as files the Godot project loads.
find_package(nlohmann_json CONFIG REQUIRED)
add_executable(GodotMuExport export/GodotMuExport.cpp)
target_link_libraries(GodotMuExport PRIVATE Game nlohmann_json::nlohmann_json)
mu_set_warnings(GodotMuExport)

# The ConnectServer and GameServer that take MuRet's client into Lorencia for its video. POSIX sockets: Linux only.
if(UNIX AND NOT APPLE)
    add_executable(GodotMuFakeServer muret/FakeLorenciaServer.cpp)
    target_link_libraries(GodotMuFakeServer PRIVATE Game)
    mu_set_warnings(GodotMuFakeServer)
endif()
