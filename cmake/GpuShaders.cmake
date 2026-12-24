# The GPU backend's shaders (ADR 0034): Render/Gpu/Shaders/*.hlsl compiled by DXC, vcpkg's directx-dxc (the manifest
# feature shader-tools, which MURET_COMPILE_SHADERS turns on before project()), into the committed GpuShaderBlobs.h.
# Two targets, neither part of ALL: gpu_shaders rewrites the header, and check_gpu_shaders fails when the committed one
# is not what DXC writes now. A build that does not change the shaders needs neither DXC nor these targets.
#
#   mu_add_gpu_shader_targets(SCRIPT <compile_gpu_shaders.py>)
function(mu_add_gpu_shader_targets)
    cmake_parse_arguments(PARSE_ARGV 0 shaders "" "SCRIPT" "")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # The port is a host tool: vcpkg installs it for the host triplet, which is not the target's when the preset sets
    # VCPKG_TARGET_TRIPLET alone (linux-x64 does: x64-linux-shared-sdl for the target, x64-linux for the host). With no
    # VCPKG_HOST_TRIPLET set, look under every triplet's tools/directx-dxc in the installed tree. MU_DXC points at
    # another dxc, for someone who has one outside vcpkg: a cache variable that is set skips the search. There is no
    # PATH fallback: on Windows the Vulkan SDK puts another dxc there, which would quietly write different blobs.
    if(VCPKG_HOST_TRIPLET)
        set(dxc_hints "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/directx-dxc")
        set(dxc_searched "${dxc_hints}")
    else()
        set(dxc_searched "${VCPKG_INSTALLED_DIR}/*/tools/directx-dxc")
        file(GLOB dxc_hints "${VCPKG_INSTALLED_DIR}/*/tools/directx-dxc")
    endif()
    find_program(MU_DXC dxc HINTS ${dxc_hints} NO_DEFAULT_PATH)
    if(NOT MU_DXC)
        message(FATAL_ERROR "MURET_COMPILE_SHADERS is ON but dxc is not in ${dxc_searched}: the manifest feature "
            "shader-tools (directx-dxc) did not install it, or pass -DMU_DXC=<path to dxc>")
    endif()

    # vcpkg's install rewrites the Linux dxc's RPATH to find ../../lib (libdxcompiler.so, libdxil.so) by itself. The
    # environment is a guard for a dxc whose RPATH misses it: without libdxil.so DXC writes DXIL without its signature,
    # which Direct3D 12 refuses.
    set(dxc_environment "")
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        get_filename_component(dxc_directory "${MU_DXC}" DIRECTORY)
        get_filename_component(dxc_library_directory "${dxc_directory}/../../lib" ABSOLUTE)
        set(dxc_environment ${CMAKE_COMMAND} -E env "LD_LIBRARY_PATH=${dxc_library_directory}")
    endif()
    set(compile_command ${dxc_environment} "${Python3_EXECUTABLE}" -I "${shaders_SCRIPT}" --dxc "${MU_DXC}")

    add_custom_target(gpu_shaders COMMAND ${compile_command}
        COMMENT "Compiling the GPU shaders with DXC into GpuShaderBlobs.h" VERBATIM USES_TERMINAL)
    add_custom_target(check_gpu_shaders COMMAND ${compile_command} --check
        COMMENT "Checking that GpuShaderBlobs.h is what DXC writes from the HLSL" VERBATIM USES_TERMINAL)
endfunction()
