# Los tests de data/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
mu_add_module_tests()
# The PNG files test_png_image decodes.
target_compile_definitions(test_png_image PRIVATE MU_CLIENT_PNG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/png")
