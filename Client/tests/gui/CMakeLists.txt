# The tests of gui/: what Engine's Gui module does with RmlUi (ADR 0036). They run without a window.
mu_add_module_tests()
# test_skin_files reads data/skins from the folder and from its own executable, as main carries its skins with
# MU_SKIN_FOLDER off (cmake/EmbedSkins.cmake).
mu_embed_skins(test_skin_files "${CMAKE_CURRENT_SOURCE_DIR}/data/skins" rota ajena)
