cmake_minimum_required(VERSION 3.25)

# Tracy's client and the profiler's zones (Client/src/engine/Diagnostics/Profiler.h). Off, nothing links Tracy. It
# comes before project(), where vcpkg reads the manifest's features.
option(MURET_PROFILER "Link Tracy's client and compile the profiler's zones" OFF)
if(MURET_PROFILER)
    list(APPEND VCPKG_MANIFEST_FEATURES profiler)
endif()

# DXC and the targets that recompile the GPU shaders (cmake/GpuShaders.cmake, Client/tools/shaders/). Off, the build
# uses the committed GpuShaderBlobs.h and needs no shader compiler. Before project(), like MURET_PROFILER.
option(MURET_COMPILE_SHADERS "Recompile the GPU shaders with DXC" OFF)
if(MURET_COMPILE_SHADERS)
    list(APPEND VCPKG_MANIFEST_FEATURES shader-tools)
endif()

# The commit a build comes from: the first 12 characters go in a crash report's version (ADR 0033). A release build
# passes it (-DMU_BUILD_COMMIT=$GITHUB_SHA); a local one is "local".
set(MU_BUILD_COMMIT "local" CACHE STRING "The commit the build comes from, for the crash reports' version")

project(MuRet
    VERSION 0.1.0
    DESCRIPTION "Servidores y cliente de MU Online 1.02 reescritos en C++20"
    LANGUAGES CXX)

# Debug information in a build that ships (build.ps1 -Package), for the crash reports' symbols (ADR 0033). Off, the
# build is the same as before. MSVC: /Z7 puts it in each object file, so parallel compiles need no shared PDB server
# (/Zi's) and a compiler cache such as ccache could store the objects; the link writes the PDB, and /OPT:REF and
# /OPT:ICF keep the binary as small as without /DEBUG. GCC: -g and a build-id, to match a binary to its symbols.
option(MU_PACKAGE_SYMBOLS "Build with debug information for the crash reports' symbols" OFF)
if(MU_PACKAGE_SYMBOLS)
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,Release,RelWithDebInfo>:Embedded>")
    add_compile_options($<$<CXX_COMPILER_ID:GNU>:-g>)
    add_link_options(
        $<$<CXX_COMPILER_ID:MSVC>:/DEBUG:FULL>
        $<$<CXX_COMPILER_ID:MSVC>:/OPT:REF>
        $<$<CXX_COMPILER_ID:MSVC>:/OPT:ICF>
        $<$<CXX_COMPILER_ID:GNU>:-Wl,--build-id>)
endif()

# C++20 estándar para todo el repo, sin extensiones del compilador (gnu++20).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# compile_commands.json para clangd / clang-tidy.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(MU_WARNINGS_AS_ERRORS "Tratar los warnings como errores" OFF)
option(MU_BUILD_TESTS "Compilar los tests de GoogleTest" ON)
option(MU_BUILD_EDITOR "Build the world editor's window (Qt 6)" OFF)

# Los fuentes están en UTF-8 (comentarios y mensajes en castellano). Sin /utf-8, MSVC los lee con
# la página de códigos de Windows: los acentos de los mensajes salen rotos y algunos bytes dan
# el warning C4819, que con /WX corta la compilación.
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

# MSBuild compila los archivos de un proyecto de a uno: ClientLib, con sus ~600 .cpp, tardaba 21
# minutos en un solo núcleo del runner de Windows mientras los otros tres esperaban (CI del
# 2026-11-19). /MP los reparte entre los núcleos. Ninja ya compila de a varios archivos, así que va
# solo con el generador de Visual Studio, que lo pasa a MultiProcessorCompilation y compila aparte
# el que crea el precompiled header (/Yc).
if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio")
    add_compile_options(/MP)
endif()

# <windows.h> (lo incluye SDL_opengl.h, entre otros) define min y max como macros y rompe
# std::min y std::max en cualquier archivo que lo vea después.
add_compile_definitions($<$<PLATFORM_ID:Windows>:NOMINMAX>)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(PrecompiledHeaders)
include(AddLibrary)
include(GpuShaders)
include(EmbedSkins)

# Los tests se registran con add_test() o gtest_discover_tests() y los corre CTest
# (ctest --preset <preset>).
enable_testing()

# Un subdirectorio por componente. Los próximos servidores se suman acá.
add_subdirectory(Server/DataServer)

# The client's binaries and the labs' go to bin/: Windows looks for an executable's DLLs beside it, and Linux gets
# $ORIGIN as its RPATH (ADR 0028).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
add_subdirectory(Client)

# labs/: el código de las N.0 del camino de aprendizaje (docs/learning/).
add_subdirectory(labs)
