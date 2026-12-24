# The tests of render_gpu/: what the Gpu library does with SDL's GPU API. The device tests open a window without
# graphics and a device on it (support/GpuTestContext.h); on CI that is Mesa's lavapipe. Without a Vulkan device they
# skip, except with MU_CLIENT_REQUIRE_GPU=1, which makes them fail: the Xvfb step of CI runs `ctest -L '^gpu$'` with
# it. They call SDL directly too (its log, the texture downloads), so they link SDL3. They carry the label gpu and
# 60 s each, like the gl ones: a stuck driver fails the test instead of the CI.
mu_add_module_tests(LINK_LIBS Gpu Platform SDL3::SDL3 LABEL gpu TIMEOUT 60)

# The shader text test reads the HLSL sources where they are.
cmake_path(SET mu_gpu_shader_dir NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../../src/engine/Render/Gpu/Shaders")
target_compile_definitions(test_gpu_shader_text PRIVATE MU_GPU_SHADER_DIR="${mu_gpu_shader_dir}")
