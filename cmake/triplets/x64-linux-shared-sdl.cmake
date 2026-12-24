# Platform and Audio share one SDL (ADR 0028), and every library of the engine one Tracy client. The LGPL Qt build is
# shared.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

if(PORT STREQUAL "sdl3" OR PORT STREQUAL "qtbase" OR PORT STREQUAL "tracy")
    set(VCPKG_LIBRARY_LINKAGE dynamic)
endif()
