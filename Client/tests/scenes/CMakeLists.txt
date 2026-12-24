# Los tests de scenes/: un ejecutable por test_*.cpp (tests/CMakeLists.txt).
mu_add_module_tests(XOR_REMAP test_login_scene_loopback.cpp)

# Where the recorded data of the families' ported drawings and behavior is (tests/data/<family>/), which test_bar_view and
# test_bar_scenes read: bar/split-before.txt (the bar's drawings before its split into a view and its drawing, bar Task
# 4) and bar/presses.txt (what each press on the bar did with the ported rectangles, bar Task 6).
target_compile_definitions(test_bar_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_bar_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The front end's recording (front end Task 2): front-end/quads.txt and handoff.txt (every window and layer's quads before the
# front end's 2D moved), login-presses.txt and selection-presses.txt (what each press did) and preview.txt (the create
# preview's viewport).
target_compile_definitions(test_front_end_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The login views test (front end Task 3) compares the split drawing with front-end/quads.txt and handoff.txt.
target_compile_definitions(test_login_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The selection views test (front end Task 5) compares the split drawing with the same data and the preview's viewports.
target_compile_definitions(test_selection_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The loading views test (front end Task 7) compares the split drawing with the same data.
target_compile_definitions(test_loading_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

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

# The character, pet and quest windows' recorded data (tests/data/character/, pet/ and quest/, character Task 2): quads.txt and
# handoff.txt (the drawings at two sizes), after.txt (what they leave in the DC), items.txt (the quest's asked items in 3D)
# and presses.txt (the behavior scripts).
target_compile_definitions(test_character_family_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The tooltips' recorded data (tests/data/tooltips/, tooltips Task 1): box-quads.txt and box-after.txt (the box of
# 0x5af090 at two sizes, before it had a view).
target_compile_definitions(test_tooltip_box PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The item, repair, pet and sale tooltips' recorded data (tests/data/tooltips/, tooltips Task 2): items-quads.txt,
# items-after.txt, items-handoff.txt and items-presses.txt.
target_compile_definitions(test_item_tooltip_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The help overlays' recorded data (tests/data/tooltips/, tooltips Task 7): helps-quads.txt, helps-after.txt,
# helps-handoff.txt and helps-presses.txt.
target_compile_definitions(test_help_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The skill, status and set tooltips' recorded data (tests/data/tooltips/, tooltips Task 4): skills-quads.txt,
# skills-after.txt, skills-handoff.txt and skills-presses.txt.
target_compile_definitions(test_skill_tooltip_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
