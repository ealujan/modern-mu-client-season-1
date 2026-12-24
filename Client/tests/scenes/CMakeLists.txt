# Los tests de scenes/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
mu_add_module_tests(XOR_REMAP test_login_scene_loopback.cpp)

# The bar's drawings recorded before its split into a view and its drawing (bar Task 4), which test_bar_view reads.
target_compile_definitions(test_bar_view PRIVATE MU_CLIENT_BAR_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data/bar")
