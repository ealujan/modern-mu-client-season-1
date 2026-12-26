# The tests of render_parity/: OpenGL and SDL GPU draw the same frames (support/ParityPictures.h). Each opens a window
# with OpenGL and another without graphics for SDL GPU's device: on CI, Mesa's llvmpipe and lavapipe. A side that cannot
# open skips the test, except with MU_CLIENT_REQUIRE_GL=1 or MU_CLIENT_REQUIRE_GPU=1, which make it fail: the Xvfb step
# of CI that runs `ctest -L '^gpu$'` sets both. They carry the label gpu and 120 s each: a test opens both devices.
mu_add_module_tests(LINK_LIBS ParityTestSupport OpenGL Gpu Platform SDL3::SDL3 LABEL gpu TIMEOUT 120)
# test_run_parity plays the behavior golden's scenes (support/ScriptedClientRun.h) through App::GameClient, so it
# reaches the app and mu_add_test links it with ClientLib and Game too. The tests read the scenes and the recorded quads
# through RepoDir() and RecordedDataDir() (support/GoldenDir.h), never a path fixed at build time: they are packaged to
# run on a PC without the repo (Client/tools/windows/build.ps1 -GraphicsTests).
# test_damage_pixels: the recorded damage numbers (data/damage/, over the world Task 9).
target_compile_definitions(test_damage_pixels PRIVATE MU_CLIENT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../data")
