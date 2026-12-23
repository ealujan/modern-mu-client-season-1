# Los tests de ui/ (CL5.5): los widgets, la lista de servidores, la cuenta y los avisos, sin GL ni
# red. Un ejecutable por test_*.cpp (tests/CMakeLists.txt).
mu_add_module_tests()

# The old windows' recorded data (tests/data/friends/, social Task 7): quads.txt and handoff.txt (the windows' drawings at two
# sizes), after.txt (the rand(), the DC and the controls they leave) and presses.txt (the behavior script).
target_compile_definitions(test_old_window_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_message_views (chat Task 6) reads the messages' recording (data/messages/, chat Task 1).
target_compile_definitions(test_message_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
