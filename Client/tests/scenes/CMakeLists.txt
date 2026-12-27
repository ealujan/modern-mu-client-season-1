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

# The chat's recorded data (tests/data/chat/ and tests/data/messages/, chat Task 1): quads.txt and handoff.txt (the log's,
# the input's, the message area's and the centred notices' drawings at two sizes), after.txt (what they leave), real-
# handoff.txt (the batch the real scenes' frames hand over) and presses.txt (the behavior scripts).
target_compile_definitions(test_chat_record PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_chat_views (the views the chat fills, chat Task 3) and test_chat_scenes (presses.txt and handoff.txt through the
# documents, chat Task 5) read the same data.
target_compile_definitions(test_chat_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_chat_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The HUD's notices and the heads' recorded data (tests/data/hud-notices/ and tests/data/heads/, chat Task 2): quads.txt and
# handoff.txt (the drawings at two sizes, the hand-offs in and out), after.txt (what they leave, with each text's bytes in
# hex), presses.txt (the behavior script) and real-handoff.txt (what a real frame hands over at the cuts).
target_compile_definitions(test_hud_notices_record PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_message_scenes (chat Task 6) reads the messages' recording (data/messages/, chat Task 1).
target_compile_definitions(test_message_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The HUD's notices as views (chat Task 8) replay data/hud-notices/.
target_compile_definitions(test_hud_notice_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The heads' views and their presses (chat Task 10) compare with data/heads/.
target_compile_definitions(test_head_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_head_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_hud_notice_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The dialogs' recorded data (tests/data/dialogs/, dialogs Task 1): quads.txt and handoff.txt (the dialogs', the panels'
# dialog's and the /move window's drawings at their sizes), after.txt (what they leave: the rand(), the globals, the DC)
# and items.txt (where the dialog's 3D item stands).
target_compile_definitions(test_dialog_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_dialog_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The character, pet and quest windows' recorded data (tests/data/character/, pet/ and quest/, character Task 2): quads.txt and
# handoff.txt (the drawings at two sizes), after.txt (what they leave in the DC), items.txt (the quest's asked items in 3D)
# and presses.txt (the behavior scripts).
target_compile_definitions(test_character_family_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The shop family's recorded data (tests/data/shop/): grids/ (shop Task 1) and tienda/, baul/ and acuerdo/ (shop Task 4:
# quads.txt, handoff.txt, after.txt and presses.txt of the NPC shop, the vault and window 0x2000).
target_compile_definitions(test_npc_window_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The same windows as fills of views (shop Task 5) replay after.txt and handoff.txt.
target_compile_definitions(test_npc_window_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The tooltips' recorded data (tests/data/tooltips/, tooltips Task 1): box-quads.txt and box-after.txt (the box of
# 0x5af090 at two sizes, before it had a view).
target_compile_definitions(test_tooltip_box PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The item, repair, pet and sale tooltips' recorded data (tests/data/tooltips/, tooltips Task 2): items-quads.txt,
# items-after.txt, items-handoff.txt and items-presses.txt.
target_compile_definitions(test_item_tooltip_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# support/TooltipDocuments.h also holds the pixel fixture of render_parity, whose header names GL 1.x functions.
target_compile_definitions(test_item_tooltip_scenes PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)

# The help overlays' recorded data (tests/data/tooltips/, tooltips Task 7): helps-quads.txt, helps-after.txt,
# helps-handoff.txt and helps-presses.txt.
target_compile_definitions(test_help_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# support/TooltipDocuments.h also holds the pixel fixture of render_parity, whose header names GL 1.x functions.
target_compile_definitions(test_help_scenes PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)
# The skill, status and set tooltips' recorded data (tests/data/tooltips/, tooltips Task 4): skills-quads.txt,
# skills-after.txt, skills-handoff.txt and skills-presses.txt.
target_compile_definitions(test_skill_tooltip_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# support/TooltipDocuments.h also holds the pixel fixture of render_parity, whose header names GL 1.x functions.
target_compile_definitions(test_skill_tooltip_scenes PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)
target_compile_definitions(test_character_view PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The event windows' recorded data (tests/data/events/, events Task 2): quads.txt, handoff.txt, after.txt, items.txt,
# presses-npc.txt and presses-fichas.txt.
target_compile_definitions(test_event_window_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The event windows' views (events Task 3) read the recorded texts of data/events/after.txt.
target_compile_definitions(test_event_window_views PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# The castle windows' recorded data (tests/data/castle/, events Task 6): quads.txt, handoff.txt, after.txt and the three
# presses files.
target_compile_definitions(test_castle_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The shop family's recorded data (tests/data/shop/, shop Task 1): grids/handoff.txt, after.txt and items.txt (what stage
# 28 leaves and the 3D items at two sizes) and the grids' press scripts (grids/presses-*.txt).
target_compile_definitions(test_shop_grid_scenes PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
