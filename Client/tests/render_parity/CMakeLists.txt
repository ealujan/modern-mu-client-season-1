# The tests of render_parity/: OpenGL and SDL GPU draw the same frames (support/ParityPictures.h). Each opens a window
# with OpenGL and another without graphics for SDL GPU's device: on CI, Mesa's llvmpipe and lavapipe. A side that cannot
# open skips the test, except with MU_CLIENT_REQUIRE_GL=1 or MU_CLIENT_REQUIRE_GPU=1, which make it fail: the Xvfb step
# of CI that runs `ctest -L '^gpu$'` sets both. They carry the label gpu and 120 s each: a test opens both devices.
mu_add_module_tests(LINK_LIBS ParityTestSupport OpenGL Gpu Platform SDL3::SDL3 LABEL gpu TIMEOUT 120)
# test_run_parity plays the behavior golden's scenes (support/ScriptedClientRun.h) through App::GameClient, so it
# reaches the app and mu_add_test links it with ClientLib and Game too; it reads the scenes from their folder.
cmake_path(SET mu_characterization_dir NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../characterization")
target_compile_definitions(test_run_parity PRIVATE MU_CHARACTERIZATION_DIR="${mu_characterization_dir}")
# test_bar_pixels draws the bar's recorded ported quads (data/bar), so it reads the recorded data.
target_compile_definitions(test_bar_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_inventory_pixels does the same with the inventory's recorded quads (data/inventory).
target_compile_definitions(test_inventory_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_front_end_pixels does the same with the front end's recorded quads (data/front-end).
target_compile_definitions(test_front_end_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_party_pixels does the same with the party's, the commands' and the duel's recorded quads (data/party).
target_compile_definitions(test_party_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_character_pixels does the same with the character window's recorded quads (data/character).
target_compile_definitions(test_character_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
target_compile_definitions(test_pet_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_quest_pixels does the same with the quest window's recorded quads (data/quest).
target_compile_definitions(test_quest_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_guild_pixels does the same with the guild's recorded quads (data/guild).
target_compile_definitions(test_guild_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_friend_pixels does the same with the old windows' recorded quads (data/friends).
target_compile_definitions(test_friend_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_tooltip_pixels does the same with the tooltips' recorded box (data/tooltips).
target_compile_definitions(test_tooltip_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_item_tooltip_pixels: the same with the item, repair, pet and sale tooltips' recorded quads.
target_compile_definitions(test_item_tooltip_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_skill_tooltip_pixels reads the skill, status and set tooltips' recorded quads (tooltips Task 4).
target_compile_definitions(test_skill_tooltip_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_help_pixels does the same with the help overlays' recorded boxes (data/tooltips/helps-quads.txt).
target_compile_definitions(test_help_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")

# test_crowd_frame_time measures the crowd of the heads' recording (chat Tasks 2 and 11) and writes
# data/heads/crowd-documents.txt, with
# MU_MEASURE_CROWD=1.
target_compile_definitions(test_crowd_frame_time PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_chat_pixels does the same with the chat log's and the input's recorded quads (data/chat).
target_compile_definitions(test_chat_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_message_pixels reads the messages' recorded quads (data/messages, chat Task 7).
target_compile_definitions(test_message_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_hud_notice_pixels reads the notices' recorded quads (data/hud-notices, chat Task 9).
target_compile_definitions(test_hud_notice_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_head_pixels reads the heads' recorded quads (data/heads, chat Task 11).
target_compile_definitions(test_head_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_dialog_pixels does the same with the dialogs' recorded quads (data/dialogs).
target_compile_definitions(test_dialog_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
