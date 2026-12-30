# Los tests de app/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
# Each system tests its own command line syntax (App/CommandLinePosix.cpp or App/CommandLineWindows.cpp).
if(WIN32)
    set(other_system_test test_command_line_posix.cpp)
else()
    set(other_system_test test_command_line_windows.cpp)
endif()
mu_add_module_tests(
    OTHER_SYSTEM ${other_system_test}
    XOR_REMAP test_server_session_loopback.cpp test_server_session_xor_remap.cpp
    EXCLUDE test_make_obfuscation.cpp test_interface_host.cpp test_host_devices.cpp)

# MakeObfuscation() is the one MU_XOR_REMAP picked for Main: the test compiles the same source and expects its mask.
mu_add_test(NAME test_make_obfuscation SOURCES test_make_obfuscation.cpp ${MU_MAKE_OBFUSCATION_SOURCE})
if(MU_XOR_REMAP)
    target_link_libraries(test_make_obfuscation PRIVATE XorRemap)
    target_compile_definitions(test_make_obfuscation PRIVATE MU_TEST_INBOUND_MASK=0xAA)
else()
    target_compile_definitions(test_make_obfuscation PRIVATE MU_TEST_INBOUND_MASK=0x00)
endif()

# The reports' death tests start the Crashpad handler vcpkg installed.
target_link_libraries(test_crash_reports PRIVATE CrashReports)
target_compile_definitions(test_crash_reports PRIVATE MU_CRASHPAD_HANDLER_DIR="${MU_CRASHPAD_HANDLER_DIR}")

# Main's own source, which no library holds.
mu_add_test(NAME test_host_devices SOURCES test_host_devices.cpp ../../src/app/Main/HostDevices.cpp)

# The game's interface host (Main/InterfaceHost.cpp) compiled into its test, with the skin build Main has: the repository's
# folder with MU_SKIN_FOLDER, the skins inside the executable without it.
mu_add_test(NAME test_interface_host SOURCES test_interface_host.cpp ../../src/app/Main/InterfaceHost.cpp)
target_compile_definitions(test_interface_host PRIVATE MU_SKIN="season1")
if(MU_SKIN_FOLDER)
    target_compile_definitions(test_interface_host PRIVATE MU_SKIN_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/../../assets/Interface")
else()
    mu_embed_skins(test_interface_host "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/Interface/skins" season1)
endif()

# The shipped catalogs, beside the skins (App/Languages.h).
target_compile_definitions(test_languages PRIVATE MU_INTERFACE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/../../assets/Interface")
