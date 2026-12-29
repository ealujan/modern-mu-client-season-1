# tinygettext, only what engine/I18n uses (README.md). A static library that goes inside Engine, without our warning
# flags and without exporting its symbols.
add_library(tinygettext STATIC
    src/dictionary.cpp
    src/iconv.cpp
    src/log.cpp
    src/plural_forms.cpp
    src/po_parser.cpp)
target_compile_features(tinygettext PRIVATE cxx_std_20)
target_include_directories(tinygettext SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
# No iconv and no SDL: a .po file is UTF-8.
target_compile_definitions(tinygettext PUBLIC TINYGETTEXT_UTF8_ONLY)
set_target_properties(tinygettext PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON)
