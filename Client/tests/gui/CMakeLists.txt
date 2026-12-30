# The tests of gui/: what Engine's Gui module does with RmlUi (ADR 0036). They run without a window.
mu_add_module_tests(EXCLUDE test_season1_options.cpp test_season1_on_gl.cpp)
# Its WritesThePictures draws the options panel with OpenGL offscreen and writes PNG files, only when MU_GUI_PICTURES
# names a folder.
mu_add_test(NAME test_season1_options SOURCES test_season1_options.cpp LINK_LIBS GlTestSupport SDL3::SDL3)
# Its ATextWithABackgroundDrawsAsTheGame draws with OpenGL and reads the pixels: the label gl runs it in CI's Xvfb step,
# and without a display it skips, as render_gl/'s do.
mu_add_test(NAME test_season1_on_gl SOURCES test_season1_on_gl.cpp LINK_LIBS GlTestSupport SDL3::SDL3 LABEL gl)
# test_skin_files reads data/skins from the folder and from its own executable, as main carries its skins with
# MU_SKIN_FOLDER off (cmake/EmbedSkins.cmake).
mu_embed_skins(test_skin_files "${CMAKE_CURRENT_SOURCE_DIR}/data/skins" rota ajena)
# The skins test opens every window as the game does, from the folder and from an executable that carries the example.
mu_embed_skins(test_skins "${CMAKE_CURRENT_SOURCE_DIR}/../../assets/Interface/skins" ejemplo)
# The families' recorded data (tests/data/<family>/): the bar's ported layers, recorded before its drawing was deleted
# (bar Task 7), which test_season1_bar reads.
target_compile_definitions(test_season1_bar PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_inventory: the inventory's ported quads (data/inventory/quads.txt), recorded before its drawing was deleted
# (inventory Task 4).
target_compile_definitions(test_season1_inventory PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_login: the front end's recorded quads (data/front-end/quads.txt), recorded before the login's ported drawing
# was deleted (front end Task 4).
target_compile_definitions(test_season1_login PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_selection: the same recorded quads, for the selection's windows (front end Task 6).
target_compile_definitions(test_season1_selection PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_character: the character window's recorded quads (data/character/), recorded before its drawing was
# deleted (character Task 7).
target_compile_definitions(test_season1_character PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_party: the party's, the commands' and the duel's ported quads (data/party/quads.txt), recorded before
# their drawings were deleted (social Task 3).
target_compile_definitions(test_season1_party PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_pet does what the party's does with the pet window's and the raven label's (data/pet).
target_compile_definitions(test_season1_pet PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_quest does what the party's does with the quest window's (data/quest).
target_compile_definitions(test_season1_quest PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_guild: the guild's ported quads (data/guild/quads.txt), recorded before its drawing was deleted (social
# Task 5), which test_season1_guild reads.
target_compile_definitions(test_season1_guild PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_friends: the old windows' ported quads (data/friends/quads.txt), recorded before their drawing was
# deleted (social Task 7), which it reads.
target_compile_definitions(test_season1_friends PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_tooltips: the tooltips' recorded box (data/tooltips/box-quads.txt, tooltips Task 1).
target_compile_definitions(test_season1_tooltips PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# support/TooltipDocuments.h also holds the pixel fixture of render_parity, whose header names GL 1.x functions.
target_compile_definitions(test_season1_tooltips PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)
target_compile_definitions(test_example_tooltips PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)
# test_season1_chat: the chat's recorded quads and afters (data/chat), recorded before its drawing was deleted (chat
# Task 5).
target_compile_definitions(test_season1_chat PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_messages reads the messages' recorded quads and afters (data/messages), recorded before their drawing was
# deleted (chat Task 7).
target_compile_definitions(test_season1_messages PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_heads reads the heads' recorded quads (data/heads, chat Task 11).
target_compile_definitions(test_season1_heads PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_hud_notices reads the notices' recorded quads and afters (data/hud-notices).
target_compile_definitions(test_season1_hud_notices PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# support/TooltipDocuments.h also holds the pixel fixture of render_parity, whose header names GL 1.x functions.
target_compile_definitions(test_season1_hud_notices PRIVATE SDL_OPENGL_1_FUNCTION_TYPEDEFS)
# test_season1_dialogs: the dialogs' ported quads (data/dialogs/quads.txt), which it reads (dialogs Task 4).
target_compile_definitions(test_season1_dialogs PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_castle does the same with the castle windows' (data/castle, events Task 9).
target_compile_definitions(test_season1_castle PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_siege: the battle's ported quads (data/siege/quads.txt, events Task 11).
target_compile_definitions(test_season1_siege PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_events does the same with the event NPC windows' (data/events, events Task 4).
target_compile_definitions(test_season1_events PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_grid_numbers: the ported numbers of the shop family's grids (data/shop/grids/quads.txt, shop Task 1).
target_compile_definitions(test_season1_grid_numbers PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_npc_shop: the NPC shop's ported quads (data/shop/tienda/quads.txt), recorded before its drawing was
# deleted (shop Task 6).
target_compile_definitions(test_season1_npc_shop PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# test_season1_vault and test_season1_agreement: the same with the warehouse's and window 0x2000's (data/shop/baul and
# data/shop/acuerdo). test_season1_trade and test_season1_personal_shop: the same with the trade's (data/shop/comercio,
# shop Task 10) and the personal shops' (data/shop/tienda-personal, shop Task 11).
foreach(npc_window_test test_season1_vault test_season1_agreement test_season1_trade test_season1_personal_shop)
    target_compile_definitions(${npc_window_test} PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
endforeach()
# test_season1_notices: the event notices' ported quads (data/notices/quads.txt, events Task 16).
target_compile_definitions(test_season1_notices PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
# The example's words are English in its documents and Spanish in lang/es.po: the tests that look at its texts run in both
# (support/SkinDocuments.h reads the variable), so a word that does not fit shows in either.
file(GLOB example_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/test_example_*.cpp")
foreach(example_test IN LISTS example_tests)
    cmake_path(GET example_test STEM example_test)
    gtest_discover_tests(${example_test} TEST_PREFIX "Spanish." TEST_FILTER "*Whole*:*Text*"
        DISCOVERY_TIMEOUT ${MU_TEST_DISCOVERY_TIMEOUT}
        PROPERTIES TIMEOUT ${MU_TEST_CASE_TIMEOUT} ENVIRONMENT_MODIFICATION "MU_CLIENT_SKIN_LANGUAGE=set:es")
endforeach()
