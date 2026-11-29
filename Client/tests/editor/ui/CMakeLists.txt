# Qt's compile flags differ from those of EngineTestSupport's PCH.
set(MU_PRECOMPILED_HEADERS OFF)

add_library(EditorUiTestSupport STATIC support/FakePrompts.cpp support/TestApplication.cpp)
target_link_libraries(EditorUiTestSupport PUBLIC EditorUi PRIVATE EngineTestSupport)
mu_set_warnings(EditorUiTestSupport)

mu_add_module_tests(LINK_LIBS EditorUi EditorTestSupport EditorUiTestSupport Qt6::Test)

add_test(NAME MuWorldEditor.Starts COMMAND $<TARGET_FILE:muworldeditor> -platform offscreen --version)
set_tests_properties(MuWorldEditor.Starts PROPERTIES PASS_REGULAR_EXPRESSION "(^|\n)muworldeditor 0\\.1\\.0")
