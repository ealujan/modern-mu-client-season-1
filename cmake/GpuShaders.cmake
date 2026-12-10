# The GPU backend's shaders (ADR 0034): Render/Gpu/Shaders/*.hlsl compiled by DXC, vcpkg's directx-dxc (the manifest
# feature shader-tools, which MURET_COMPILE_SHADERS turns on before project()), into the committed GpuShaderBlobs.h.
# Two targets, neither part of ALL: gpu_shaders rewrites the header, and check_gpu_shaders fails when the committed one
# is not what DXC writes now. A build that does not change the shaders needs neither DXC nor these targets.
#
#   mu_add_gpu_shader_targets(SCRIPT <compile_gpu_shaders.py>)
function(mu_add_gpu_shader_targets)
    cmake_parse_arguments(PARSE_ARGV 0 shaders "" "SCRIPT" "")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # The port is a host tool: it installs for the host triplet, with the tool in tools/directx-dxc/.
    if(NOT VCPKG_HOST_TRIPLET)
        set(VCPKG_HOST_TRIPLET "${VCPKG_TARGET_TRIPLET}")
    endif()
    set(host_root "${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}")
    # MU_DXC points at another dxc, for someone who has one outside vcpkg.
    find_program(MU_DXC dxc HINTS "${host_root}/tools/directx-dxc" NO_DEFAULT_PATH)
    find_program(MU_DXC dxc)
    if(NOT MU_DXC)
        message(FATAL_ERROR "MURET_COMPILE_SHADERS is ON but dxc is not in ${host_root}/tools/directx-dxc: "
            "the manifest feature shader-tools (directx-dxc) did not install it, or pass -DMU_DXC=<path to dxc>")
    endif()

    # The Linux binary's RPATH ($ORIGIN/../lib) misses libdxcompiler.so and libdxil.so in vcpkg's layout. Without
    # libdxil.so DXC writes DXIL without its signature, which Direct3D 12 refuses.
    set(dxc_environment "")
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(dxc_environment ${CMAKE_COMMAND} -E env "LD_LIBRARY_PATH=${host_root}/lib")
    endif()
    set(compile_command ${dxc_environment} "${Python3_EXECUTABLE}" -I "${shaders_SCRIPT}" --dxc "${MU_DXC}")

    add_custom_target(gpu_shaders COMMAND ${compile_command}
        COMMENT "Compiling the GPU shaders with DXC into GpuShaderBlobs.h" VERBATIM USES_TERMINAL)
    add_custom_target(check_gpu_shaders COMMAND ${compile_command} --check
        COMMENT "Checking that GpuShaderBlobs.h is what DXC writes from the HLSL" VERBATIM USES_TERMINAL)
endfunction()
