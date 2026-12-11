# The tests of render_parity/: OpenGL and SDL GPU draw the same frames (support/ParityPictures.h). Each opens a window
# with OpenGL and another without graphics for SDL GPU's device: on CI, Mesa's llvmpipe and lavapipe. A side that cannot
# open skips the test, except with MU_CLIENT_REQUIRE_GL=1 or MU_CLIENT_REQUIRE_GPU=1, which make it fail: the Xvfb step
# of CI that runs `ctest -L '^gpu$'` sets both. They carry the label gpu and 120 s each: a test opens both devices.
mu_add_module_tests(LINK_LIBS ParityTestSupport OpenGL Gpu Platform SDL3::SDL3 LABEL gpu TIMEOUT 120)
