# Platform and Audio share one SDL (ADR 0028). The LGPL Qt build is shared.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)

if(PORT STREQUAL "sdl3" OR PORT STREQUAL "qtbase")
    set(VCPKG_LIBRARY_LINKAGE dynamic)
endif()
