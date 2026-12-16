# Los tests de scenes/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
mu_add_module_tests(XOR_REMAP test_login_scene_loopback.cpp)

# Where the recorded data of the families' ported drawings and behavior is (tests/data/<family>/), which test_bar_view and
# test_bar_scenes read: bar/split-before.txt (the bar's drawings before its split into a view and its drawing, bar Task
# 4) and bar/presses.txt (what each press on the bar did with the ported rectangles, bar Task 6).
target_compile_definitions(test_bar_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_bar_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The inventory's recorded data (tests/data/inventory/, inventory Task 3): quads.txt and handoff.txt (the window's and the
# numbers' drawings at two sizes), items.txt (the 3D items' placements) and presses.txt (the behavior script).
target_compile_definitions(test_inventory_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_inventory_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The party's, the commands' and the duel's recorded data (tests/data/party/, social Task 2): quads.txt and handoff.txt
# (the drawings at two sizes), after.txt (what they leave in the DC) and presses.txt (the behavior script).
target_compile_definitions(test_party_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_party_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The guild's recorded data (tests/data/guild/, social Task 5): quads.txt and handoff.txt (the windows' drawings at two
# sizes), after.txt (what they leave: the rand(), the DC, the controls and the uploads) and presses.txt (the behavior
# script).
target_compile_definitions(test_guild_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_guild_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The old windows' recorded data (tests/data/friends/, social Task 7): the presses' script (presses.txt).
target_compile_definitions(test_friend_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
