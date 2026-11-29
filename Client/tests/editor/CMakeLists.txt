# The world editor's tests (src/editor/), one executable per test_*.cpp. EditorTestSupport holds the fixtures they
# share (support/), included as "editor/support/...".
file(GLOB editor_support_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp")
add_library(EditorTestSupport STATIC ${editor_support_sources})
target_link_libraries(EditorTestSupport PUBLIC EditorLib GameTestSupport)
mu_set_warnings(EditorTestSupport)
mu_reuse_precompiled_headers(EditorTestSupport EngineTestSupport)

mu_add_module_tests(LINK_LIBS EditorTestSupport EditorLib)

# The muret-world skill: its recipes run as tests.
cmake_path(SET mu_skill_file NORMALIZE "${CMAKE_CURRENT_SOURCE_DIR}/../../../.claude/skills/muret-world/SKILL.md")
target_compile_definitions(test_muworld_recipes PRIVATE MU_CLIENT_SKILL_FILE="${mu_skill_file}")

if(MU_BUILD_EDITOR)
    add_subdirectory(ui)
else()
    file(GLOB editor_ui_tests CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ui/test_*.cpp")
    set_property(GLOBAL APPEND PROPERTY MU_UNBUILT_TEST_SOURCES ${editor_ui_tests})
endif()
