# Client: la reimplementación del main.exe de MU Online 1.02.
#
# The engine (src/engine/) builds as five libraries, cut by what the code sees (ADR 0028, 0034): Engine sees neither
# SDL nor OpenGL, Platform sees SDL (Platform/Sdl/), OpenGL sees OpenGL (Render/Gl/), Gpu sees SDL's GPU API
# (Render/Gpu/) and Audio sees miniaudio and SDL's audio (Audio/Miniaudio/). Game is the game (src/game/), the sixth
# library, ClientLib is the app, static until AR5, and Main is the executable (main.exe).
# The tests are in tests/, one executable per file as in sven-n/MuMain (tests/CMakeLists.txt).

find_package(SDL3 CONFIG REQUIRED)
# miniaudio and stb_vorbis (vcpkg.json, ADR 0037): single-file libraries, compiled by one source of Audio
# (Audio/Miniaudio/MiniaudioImplementation.cpp). vcpkg gives only their files; miniaudio's port is ours (cmake/ports/).
find_path(MINIAUDIO_INCLUDE_DIR miniaudio.h REQUIRED)
find_path(STB_VORBIS_INCLUDE_DIR stb_vorbis.c REQUIRED)
find_package(Threads REQUIRED)
# La libjpeg de libjpeg-turbo, para los OZJ (JpegImage.cpp). Se pide la de libjpeg-turbo y no
# cualquier libjpeg (find_package(JPEG)): es la que se comparó con la 6b del original.
find_package(libjpeg-turbo CONFIG REQUIRED)
# glm (vcpkg.json, desde la CL5.0): la matriz del 2D de OpenGL (pregunta 6 de la CL5) y, desde
# la CL6.2, los cuaterniones y las matrices de Models/ en Engine. Solo los headers: el
# puerto también arma una biblioteca (glm::glm), que no hace falta.
find_package(glm CONFIG REQUIRED)
# FreeType (vcpkg.json, desde la CL5.3): el texto en un bit de Render/Text/FreeTypeRasterizer.cpp
# (pregunta 7 de la CL5). Es el FindFreetype de CMake, que el puerto de vcpkg envuelve, y en Linux
# sin vcpkg encuentra el del sistema (libfreetype-dev).
find_package(Freetype REQUIRED)
# RmlUi (vcpkg.json, ADR 0036): the skins' documents, only in src/engine/Gui/. Its freetype feature is the same FreeType
# port as above, so Render/Text and RmlUi share one build.
find_package(RmlUi CONFIG REQUIRED)
# CLI11 (vcpkg.json, AR1.3): the command line's options, header only, used only by App/CommandLine.cpp.
find_package(CLI11 CONFIG REQUIRED)
# Crashpad (vcpkg.json, ADR 0033): the crash reports of app/CrashReports/. The handler it ships is a program of its own:
# the build keeps a copy of it, which the tests of the reports start and which is copied beside main.
# Its config links ZLIB::ZLIB, but zlib's own config on a static triplet (Linux) exports only ZLIB::ZLIBSTATIC.
find_package(ZLIB REQUIRED)
if(NOT TARGET ZLIB::ZLIB AND TARGET ZLIB::ZLIBSTATIC)
    add_library(ZLIB::ZLIB INTERFACE IMPORTED)
    target_link_libraries(ZLIB::ZLIB INTERFACE ZLIB::ZLIBSTATIC)
endif()
find_package(crashpad CONFIG REQUIRED)
set(MU_CRASHPAD_PORT_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/crashpad")
set(MU_CRASHPAD_PORT_HANDLER "${MU_CRASHPAD_PORT_DIR}/crashpad_handler${CMAKE_EXECUTABLE_SUFFIX}")
if(NOT EXISTS "${MU_CRASHPAD_PORT_HANDLER}")
    message(FATAL_ERROR "crashpad_handler is not at ${MU_CRASHPAD_PORT_HANDLER}: the crashpad port did not install it")
endif()
# On Linux the port installs the handler without the execute bits (its chmod names tools/crashpad_handler, not the copy
# in tools/crashpad/), and posix_spawn refuses it: the copy sets them. On Windows the DLLs it imports (z.dll) go along.
set(MU_CRASHPAD_HANDLER_DIR "${CMAKE_CURRENT_BINARY_DIR}/crashpad")
file(GLOB MU_CRASHPAD_PORT_DLLS "${MU_CRASHPAD_PORT_DIR}/*.dll")
file(COPY "${MU_CRASHPAD_PORT_HANDLER}" ${MU_CRASHPAD_PORT_DLLS} DESTINATION "${MU_CRASHPAD_HANDLER_DIR}"
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(MU_CRASHPAD_HANDLER "${MU_CRASHPAD_HANDLER_DIR}/crashpad_handler${CMAKE_EXECUTABLE_SUFFIX}")
# stb_image (vcpkg's stb), header only: PngImage.cpp decodes a skin's PNG (ADR 0038). vcpkg puts the header at include/,
# Ubuntu's libstb-dev at include/stb/.
find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb REQUIRED)
# nlohmann-json and picosha2 (vcpkg.json, world editor stage 3): the editor's JSON and its SHA-256, header only.
find_package(nlohmann_json CONFIG REQUIRED)
find_path(PICOSHA2_INCLUDE_DIR picosha2.h REQUIRED)

mu_add_std_pch()

# Los fuentes se juntan solos, como en MuMain: un .cpp nuevo entra al reconfigurar (CONFIGURE_DEPENDS lo mira en
# cada build). Each folder of a backend is its library's, and the rest of src/engine/ is Engine's.
set(engine_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/engine")
set(backend_folders "/src/engine/(Platform/Sdl|Audio/Miniaudio|Render/Gl|Render/Gpu)/")
file(GLOB_RECURSE engine_sources CONFIGURE_DEPENDS "${engine_dir}/*.cpp")
file(GLOB_RECURSE engine_headers CONFIGURE_DEPENDS "${engine_dir}/*.h")
list(FILTER engine_sources EXCLUDE REGEX "${backend_folders}")
list(FILTER engine_headers EXCLUDE REGEX "${backend_folders}")
# RoundedMath is an object library with its own compile options, and XorRemap a static one (both below).
list(FILTER engine_sources EXCLUDE REGEX "/src/engine/(Math/RoundedMath|Network/XorRemap)/")
list(FILTER engine_headers EXCLUDE REGEX "/src/engine/Network/XorRemap/")
# JpegErrors.h names libjpeg's types, which only Engine's own files see: it is not a header for who links Engine.
list(FILTER engine_headers EXCLUDE REGEX "/Data/Textures/JpegErrors\\.h$")

# FSIN and FCOS for MSVC x64, which has no inline assembly (Math/X87Trigonometry.asm; GCC and Clang write them inline).
# An object library of its own, without the C++ options, which ml64 does not take.
set(mu_masm_x87 OFF)
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(mu_masm_x87 ON)
    enable_language(ASM_MASM)
endif()
mu_add_library(Engine SOURCES ${engine_sources} HEADERS ${engine_headers})
if(mu_masm_x87)
    add_library(X87Trigonometry OBJECT "${engine_dir}/Math/X87Trigonometry.asm")
    set_property(TARGET X87Trigonometry PROPERTY COMPILE_OPTIONS "")
    target_sources(Engine PRIVATE $<TARGET_OBJECTS:X87Trigonometry>)
endif()
# En vcpkg, libjpeg-turbo es estática en Linux y dinámica en Windows: el target cambia de nombre.
target_link_libraries(Engine PRIVATE
    $<IF:$<TARGET_EXISTS:libjpeg-turbo::jpeg>,libjpeg-turbo::jpeg,libjpeg-turbo::jpeg-static>)
# The profiler's switch for Diagnostics/Profiler.h, generated into its own folder like the export headers. Tracy's
# client is PUBLIC: the zones live in Engine's headers and in the Game and OpenGL sources.
set(MU_PROFILER_ENABLED ${MURET_PROFILER})
set(profiler_dir "${CMAKE_CURRENT_BINARY_DIR}/profiler")
configure_file("${engine_dir}/Diagnostics/ProfilerConfig.h.in" "${profiler_dir}/ProfilerConfig.h" @ONLY)
target_sources(Engine PUBLIC FILE_SET profiler TYPE HEADERS BASE_DIRS "${profiler_dir}"
    FILES "${profiler_dir}/ProfilerConfig.h")
if(MURET_PROFILER)
    find_package(Tracy CONFIG REQUIRED)
    target_link_libraries(Engine PUBLIC Tracy::TracyClient)
endif()
# tinygettext (third_party/, vendored): the .po reader of I18n/Catalog.cpp, inside Engine and seen only by it.
add_subdirectory("${PROJECT_SOURCE_DIR}/third_party/tinygettext" tinygettext)
target_link_libraries(Engine PRIVATE tinygettext)
# stb_image is Engine's alone: only PngImage.cpp includes it.
target_include_directories(Engine SYSTEM PRIVATE "${STB_INCLUDE_DIR}")
# Sus headers quedan en FreeTypeRasterizer.cpp: nadie más los ve.
target_link_libraries(Engine PRIVATE Freetype::Freetype)
# RmlUi's headers stay in src/engine/Gui/: PRIVATE, so nobody that links Engine sees them (ADR 0028, 0036). On Windows
# rmlui.dll goes beside Engine.dll like the other vcpkg DLLs.
target_link_libraries(Engine PRIVATE RmlUi::RmlUi)
# PUBLIC: los headers de Models/ usan sus tipos (pregunta 4 del plan de la CL6). Sin
# GLM_FORCE_* ni GLM_ENABLE_EXPERIMENTAL, así el precompiled header no cambia.
target_link_libraries(Engine PUBLIC glm::glm-header-only)
add_subdirectory(src/engine/Math/RoundedMath)
target_sources(Engine PRIVATE $<TARGET_OBJECTS:RoundedMath>)
# Los sockets de Network/SocketApi.cpp (CL4.1): en Windows son de Winsock 2, ws2_32. En Linux están
# en la libc.
if(WIN32)
    target_link_libraries(Engine PRIVATE ws2_32)
endif()
# libjpeg avisa de sus errores con longjmp, y JpegImage.cpp y JpegWriter.cpp lo reciben con setjmp.
# MSVC avisa de cualquier setjmp en C++ (C4611: longjmp no corre destructores); los dos archivos
# están armados para que no haya ninguno en el medio (Decompress y Compress).
if(MSVC)
    set_source_files_properties(src/engine/Data/Textures/JpegImage.cpp src/engine/Data/Textures/JpegWriter.cpp
        PROPERTIES COMPILE_OPTIONS /wd4611)
endif()

# Platform (CL3.1): lo que ve SDL3 para la ventana y el sistema. La ventana, el contexto GL, el loader, el
# intervalo de swap y la traducción de eventos. Sus tests (tests/platform/) lo enlazan aparte.
file(GLOB_RECURSE platform_sources CONFIGURE_DEPENDS "${engine_dir}/Platform/Sdl/*.cpp")
file(GLOB_RECURSE platform_headers CONFIGURE_DEPENDS "${engine_dir}/Platform/Sdl/*.h")
# GlFunctionList.h is a list for GlLoader.h to expand, not a header to include alone.
list(FILTER platform_headers EXCLUDE REGEX "/GlFunctionList\\.h$")
# Its headers name SDL's types, so who links Platform sees SDL's headers; only who calls SDL links it.
mu_add_library(Platform SOURCES ${platform_sources} HEADERS ${platform_headers} LINK Engine SDL3::Headers)
target_link_libraries(Platform PRIVATE SDL3::SDL3)
# Linux: SDL3 is shared (cmake/triplets/), and its file goes beside the binaries as on Windows.
if(NOT WIN32 AND TARGET SDL3::SDL3-shared)
    add_custom_command(TARGET Platform POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL3::SDL3-shared>
            $<TARGET_FILE_DIR:Platform>/$<TARGET_SONAME_FILE_NAME:SDL3::SDL3-shared>
        VERBATIM)
endif()
# El registro de Platform/Sdl/SystemFonts.cpp (CL5.3): en Windows, advapi32, que MSVC ya enlaza por
# defecto; va explícito, como ws2_32.
if(WIN32)
    target_link_libraries(Platform PRIVATE advapi32)
endif()
# Los typedef PFNGL…PROC de las funciones de GL 1.x (glClear, glViewport); los de la 3.3 vienen
# siempre. Con ellos se tipan los punteros que da SDL_GL_GetProcAddress, y GlLoader.h los expone:
# por eso es PUBLIC (OpenGL, Main y los tests de platform/ los ven).
target_compile_definitions(Platform PUBLIC SDL_OPENGL_1_FUNCTION_TYPEDEFS)

# OpenGL (CL5.1): lo que habla con OpenGL. Los nombres de GL con RAII, los shaders, las texturas,
# el framebuffer de los tests y el pipeline del 2D. Llama a GL por la tabla de Platform
# (GlFunctions), así que la enlaza; lo que arma qué dibujar (Render/ sin Gl/) queda en Engine y
# se prueba sin ventana (pregunta 4 del plan de la CL5). Sus tests, en tests/render_gl/.
file(GLOB_RECURSE opengl_sources CONFIGURE_DEPENDS "${engine_dir}/Render/Gl/*.cpp")
file(GLOB_RECURSE opengl_headers CONFIGURE_DEPENDS "${engine_dir}/Render/Gl/*.h")
mu_add_library(OpenGL SOURCES ${opengl_sources} HEADERS ${opengl_headers} LINK Engine Platform)

# Gpu: SDL's GPU API, the GPU backend of Render (ADR 0034). It sees SDL3 for the GPU API only; the window's SDL_Window*
# comes from its caller, so it links neither Platform nor OpenGL. Its tests are in tests/render_gpu/.
file(GLOB_RECURSE gpu_sources CONFIGURE_DEPENDS "${engine_dir}/Render/Gpu/*.cpp")
file(GLOB_RECURSE gpu_headers CONFIGURE_DEPENDS "${engine_dir}/Render/Gpu/*.h")
# The generated blobs are not an interface: only GpuShaders.cpp includes them, and they would not compile as a header set.
list(FILTER gpu_headers EXCLUDE REGEX "/GpuShaderBlobs\\.h$")
mu_add_library(Gpu SOURCES ${gpu_sources} HEADERS ${gpu_headers} LINK Engine SDL3::Headers)
target_link_libraries(Gpu PRIVATE SDL3::SDL3)
if(MURET_COMPILE_SHADERS)
    mu_add_gpu_shader_targets(SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tools/shaders/compile_gpu_shaders.py")
endif()

# Audio: the miniaudio backend of the sound's contracts, which stay in Engine (ADR 0037). miniaudio mixes and SDL plays
# the mix on its default device: Audio opens SDL's audio itself and does not need the window.
file(GLOB_RECURSE audio_sources CONFIGURE_DEPENDS "${engine_dir}/Audio/Miniaudio/*.cpp")
file(GLOB_RECURSE audio_headers CONFIGURE_DEPENDS "${engine_dir}/Audio/Miniaudio/*.h")
mu_add_library(Audio SOURCES ${audio_sources} HEADERS ${audio_headers} LINK Engine)
# miniaudio's threads and its dlopen, which glibc 2.34 and later keep in the libc itself.
target_link_libraries(Audio PRIVATE SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
# SYSTEM: the code of both libraries is not ours, so our warnings do not reach it.
target_include_directories(Audio SYSTEM PRIVATE "${MINIAUDIO_INCLUDE_DIR}" "${STB_VORBIS_INCLUDE_DIR}")
# SDL opens the device, so miniaudio leaves out its own device code, and the game encodes no sound. Every source of
# Audio sees the same definitions: they change the layout of ma_engine.
target_compile_definitions(Audio PRIVATE MA_NO_DEVICE_IO MA_NO_ENCODING)
# miniaudio's implementation sets the system's feature macros before its first system header, which the
# standard-library precompiled header would otherwise include first.
set_source_files_properties("${engine_dir}/Audio/Miniaudio/MiniaudioImplementation.cpp"
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

# Game: the game, src/game/, linking only Engine (ADR 0028).
file(GLOB_RECURSE game_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.cpp")
file(GLOB_RECURSE game_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.h")
mu_add_library(Game SOURCES ${game_sources} HEADERS ${game_headers} LINK Engine BASE_DIR src/game)

# The interface's skins (spec 2026-12-12, § 5 and § 6). A development build, the default, reads them from
# assets/Interface/skins and has the skin tools (reload, the debugger, --skin). A player's package (build.ps1 -Package)
# turns it off: main then carries season1 and MU_SKIN inside it (cmake/EmbedSkins.cmake), and reads no folder.
option(MU_SKIN_FOLDER "Read the interface's skins from the repository's folder, with the skin tools" ON)
set(MU_SKIN "season1" CACHE STRING "The skin main carries besides season1 when MU_SKIN_FOLDER is off")

# ClientLib: the app, src/app/. main.cpp and src/app/Main/, what needs SDL or OpenGL, are Main's.
file(GLOB_RECURSE client_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/*.cpp")
list(FILTER client_sources EXCLUDE REGEX "/src/app/main\\.cpp$")
list(FILTER client_sources EXCLUDE REGEX "/src/app/(Main|CrashReports)/")
file(GLOB main_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/Main/*.cpp")
# Each system's command line syntax (App/CommandLineSystem.h).
list(FILTER client_sources EXCLUDE REGEX "/src/app/App/CommandLine(Posix|Windows)\\.cpp$")
if(WIN32)
    list(APPEND client_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/app/App/CommandLineWindows.cpp")
else()
    list(APPEND client_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/app/App/CommandLinePosix.cpp")
endif()
# MU_XOR_REMAP picks Main's MakeObfuscation (below).
list(FILTER client_sources EXCLUDE REGEX "/src/app/App/MakeObfuscation[^/]*\\.cpp$")
add_library(ClientLib STATIC ${client_sources})
target_include_directories(ClientLib PUBLIC src/app)
target_compile_features(ClientLib PUBLIC cxx_std_20)
target_link_libraries(ClientLib PUBLIC Game Engine)
target_link_libraries(ClientLib PRIVATE CLI11::CLI11)
# App/SkinBuild.h: --skin only in a development build. PUBLIC, so the app's tests know which build they test.
target_compile_definitions(ClientLib PUBLIC MU_SKIN_FOLDER=$<BOOL:${MU_SKIN_FOLDER}>)
mu_set_warnings(ClientLib)
mu_set_fidelity_flags(ClientLib)
mu_precompile_headers(ClientLib)
# MSVC: the app keeps the /bigobj it had with the game, never measured without it.
if(MSVC)
    target_compile_options(ClientLib PRIVATE /bigobj)
endif()

# CrashReports: the Crashpad adapter of Diagnostics::ICrashReporter and the start of the reports from the config. Its own
# library, so that only Main and its tests link Crashpad (ADR 0033).
file(GLOB crash_report_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/app/CrashReports/*.cpp")
add_library(CrashReports STATIC ${crash_report_sources})
target_link_libraries(CrashReports PUBLIC ClientLib)
target_link_libraries(CrashReports PRIVATE crashpad::crashpad)
target_compile_definitions(CrashReports PRIVATE MU_VERSION="${PROJECT_VERSION}" MU_BUILD_COMMIT="${MU_BUILD_COMMIT}")
mu_set_warnings(CrashReports)

# EditorLib: the world editor's modules, src/editor/ (docs/superpowers/specs/2026-11-27-world-editor-design.md), static
# and without Qt; the editor's executables link it.
file(GLOB_RECURSE editor_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/*.cpp")
list(FILTER editor_sources EXCLUDE REGEX "/src/editor/(App|Ui)/")
add_library(EditorLib STATIC ${editor_sources})
target_include_directories(EditorLib PUBLIC src/editor)
target_compile_features(EditorLib PUBLIC cxx_std_20)
target_link_libraries(EditorLib PUBLIC Game Engine nlohmann_json::nlohmann_json)
target_include_directories(EditorLib SYSTEM PRIVATE ${PICOSHA2_INCLUDE_DIR})
mu_set_warnings(EditorLib)
mu_set_fidelity_flags(EditorLib)
mu_precompile_headers(EditorLib)
target_link_libraries(EditorLib PRIVATE CLI11::CLI11)

# muworld: the world editor's command line for agents (stage 3).
add_executable(muworld src/editor/App/MuWorldMain.cpp)
target_link_libraries(muworld PRIVATE EditorLib CLI11::CLI11)
mu_set_warnings(muworld)

if(MU_BUILD_EDITOR)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Test)

    file(GLOB ui_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/editor/Ui/*.cpp")
    add_library(EditorUi STATIC ${ui_sources})
    set_target_properties(EditorUi PROPERTIES AUTOMOC ON)
    target_link_libraries(EditorUi PUBLIC EditorLib Qt6::Widgets)
    mu_set_warnings(EditorUi)

    add_executable(muworldeditor src/editor/App/MuWorldEditorMain.cpp)
    target_link_libraries(muworldeditor PRIVATE EditorUi)
    target_compile_definitions(muworldeditor PRIVATE MU_VERSION="${PROJECT_VERSION}")
    mu_set_warnings(muworldeditor)

    if(VCPKG_INSTALLED_DIR)
        cmake_path(IS_PREFIX VCPKG_INSTALLED_DIR "${Qt6_DIR}" NORMALIZE qt_from_vcpkg)
        if(qt_from_vcpkg)
            set(qt_plugins_dir "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/$<$<CONFIG:Debug>:debug/>Qt6/plugins")
            file(GENERATE OUTPUT "$<TARGET_FILE_DIR:muworldeditor>/qt.conf"
                CONTENT "[Paths]\nPlugins = \"${qt_plugins_dir}\"\n")
        endif()
    endif()
endif()

# The XOR and remap layer is not a library of its own (ADR 0028): a static target that only Main,
# test_make_obfuscation and the layer's tests link. MU_MAKE_OBFUSCATION_SOURCE defines App/MakeObfuscation.h for
# the first two.
option(MU_XOR_REMAP "Build the XOR and remap layer the lab server expects" ON)
if(MU_XOR_REMAP)
    add_library(XorRemap STATIC src/engine/Network/XorRemap/XorRemapObfuscation.cpp)
    target_link_libraries(XorRemap PUBLIC Engine)
    mu_set_warnings(XorRemap)
    set(MU_MAKE_OBFUSCATION_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/app/App/MakeObfuscationXorRemap.cpp")
else()
    set(MU_MAKE_OBFUSCATION_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/app/App/MakeObfuscationNone.cpp")
endif()

add_executable(Main
    src/app/main.cpp
    ${main_sources}
    ${MU_MAKE_OBFUSCATION_SOURCE}
)
# main.exe, as the original's (ADR 0028).
set_target_properties(Main PROPERTIES OUTPUT_NAME main)
target_link_libraries(Main PRIVATE ClientLib CrashReports Game OpenGL Gpu Platform Audio Engine SDL3::SDL3)
if(MU_XOR_REMAP)
    target_link_libraries(Main PRIVATE XorRemap)
endif()
# The skin main starts with: --skin's default in a development build, which reads the skins' folder in the repository
# (Main/InterfaceHost.cpp); the one main carries otherwise.
target_compile_definitions(Main PRIVATE MU_SKIN="${MU_SKIN}")
if(MU_SKIN_FOLDER)
    target_compile_definitions(Main PRIVATE MU_SKIN_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/assets/Interface")
else()
    mu_embed_skins(Main "${CMAKE_CURRENT_SOURCE_DIR}/assets/Interface/skins" ${MU_SKIN})
endif()
# La versión que muestra el login (el texto 456 de Text.bmd, CL5.4): la del proyecto.
target_compile_definitions(Main PRIVATE MU_VERSION="${PROJECT_VERSION}")
mu_set_warnings(Main)
# The handler beside main, where StartCrashReports looks for it, with its execute bits. On Windows the DLLs it imports
# (z.dll) go along, since the loader looks for them in the handler's own folder.
set(MU_CRASHPAD_HANDLER_FILES "${MU_CRASHPAD_HANDLER}")
if(WIN32)
    file(GLOB MU_CRASHPAD_HANDLER_DLLS "${MU_CRASHPAD_HANDLER_DIR}/*.dll")
    list(APPEND MU_CRASHPAD_HANDLER_FILES ${MU_CRASHPAD_HANDLER_DLLS})
endif()
add_custom_command(TARGET Main POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MU_CRASHPAD_HANDLER_FILES} "$<TARGET_FILE_DIR:Main>"
    VERBATIM)

# The crowd scene's server (tools/crowd/README.md): Lorencia with 150 monsters around the hero, to measure frame costs.
# POSIX sockets: Linux only.
option(MURET_CROWD_SERVER "Build CrowdServer, the crowd scene's fake ConnectServer and GameServer (Linux)" OFF)
if(MURET_CROWD_SERVER)
    add_subdirectory(tools/crowd)
endif()

if(MU_BUILD_TESTS)
    add_subdirectory(tests)

    # Main arranca (encuentra SDL3, en Windows la DLL) y rechaza un argumento malo antes de abrir
    # la ventana, así que corre sin pantalla. Si faltara la DLL, no imprimiría nada y fallaría.
    add_test(NAME Client.Main.RejectsBadArguments COMMAND Main --frames 0)
    set_tests_properties(Client.Main.RejectsBadArguments PROPERTIES
        PASS_REGULAR_EXPRESSION "--frames needs a number greater than 0")
    # A bad port stops before SDL_Init with ParsePort's message (CL3.4). PASS_REGULAR_EXPRESSION
    # checks only the output, not the exit code.
    add_test(NAME Client.Main.RejectsBadPort COMMAND Main --host 127.0.0.1 --port 0)
    set_tests_properties(Client.Main.RejectsBadPort PROPERTIES
        PASS_REGULAR_EXPRESSION "--port: the port must be from 1 to 65535")
    # The launcher's form is Windows only; Linux ignores it (AR1.3).
    if(WIN32)
        add_test(NAME Client.Main.RejectsBadLauncherPort COMMAND Main connect /u127.0.0.1 /p0)
        set_tests_properties(Client.Main.RejectsBadLauncherPort PROPERTIES
            PASS_REGULAR_EXPRESSION "/p: the port must be from 1 to 65535")
    endif()
    # Without PASS_REGULAR_EXPRESSION, a test passes only with exit code 0.
    add_test(NAME Client.Main.PrintsTheHelp COMMAND Main --help)
    add_test(NAME Client.Main.PrintsTheVersion COMMAND Main --version)
    set_tests_properties(Client.Main.PrintsTheVersion PROPERTIES
        PASS_REGULAR_EXPRESSION "MuRet client ${PROJECT_VERSION}")
    add_test(NAME Client.Main.AnUnknownOptionShowsTheUsage COMMAND Main --fullscreen)
    set_tests_properties(Client.Main.AnUnknownOptionShowsTheUsage PROPERTIES
        PASS_REGULAR_EXPRESSION "unknown option \"--fullscreen\".*Usage: Main")
    # Q-C35: una carpeta de datos que no existe se nombra, antes de SDL_Init (Resolve).
    add_test(NAME Client.Main.NamesTheMissingDataFolder
        COMMAND Main --data ${CMAKE_CURRENT_BINARY_DIR}/no-existe-esta-carpeta-de-datos)
    set_tests_properties(Client.Main.NamesTheMissingDataFolder PROPERTIES
        PASS_REGULAR_EXPRESSION "no existe la carpeta de datos .*no-existe-esta-carpeta-de-datos")
    # Los argumentos llegan en UTF-8 (main.cpp incluye SDL_main.h): --data nombra un archivo con
    # "Ł" y "データ", que no están en la página ANSI. Si llegan bien, Resolve lo encuentra y dice
    # que no es una carpeta; sin SDL_main.h, en Windows llegarían cambiados por "?" y diría que no
    # existe. Mira el sistema de archivos y no la salida, que CTest puede leer en otra página. En
    # Linux pasa también sin SDL_main.h: los bytes van tal cual.
    set(utf8_data_file "${CMAKE_CURRENT_BINARY_DIR}/datos-Łukasz-データ")
    file(WRITE "${utf8_data_file}" "")
    add_test(NAME Client.Main.ReadsTheDataPathInUtf8 COMMAND Main --data "${utf8_data_file}")
    set_tests_properties(Client.Main.ReadsTheDataPathInUtf8 PROPERTIES
        PASS_REGULAR_EXPRESSION "la carpeta de datos .* no es una carpeta")
    # Con un host y --auto-login (CL5.5), primero la cuenta y la clave del entorno (pregunta 7 del
    # plan de la CL4): sin las variables, la salida nombra las dos, antes de mirar las claves y sin
    # red ni ventana.
    add_test(NAME Client.Main.ConnectWithoutCredentialsNamesThem
        COMMAND Main --host 127.0.0.1 --port 44405 --auto-login)
    set_tests_properties(Client.Main.ConnectWithoutCredentialsNamesThem PROPERTIES
        PASS_REGULAR_EXPRESSION "falta MU_CLIENT_ACCOUNT; falta MU_CLIENT_PASSWORD")
    # --auto-login sin un host no tiene a qué entrar: Resolve lo dice antes de abrir la ventana.
    add_test(NAME Client.Main.AutoLoginWithoutAServerSaysSo COMMAND Main --auto-login)
    set_tests_properties(Client.Main.AutoLoginWithoutAServerSaysSo PROPERTIES
        PASS_REGULAR_EXPRESSION "--auto-login needs a server")
    # Sin --auto-login, la cuenta la teclea el jugador y el entorno no se mira: un host pide solo
    # las claves de la conexión. Una carpeta de datos vacía no las tiene, y la salida nombra
    # Enc1.dat y Dec2.dat, sin abrir la ventana.
    set(empty_data_folder "${CMAKE_CURRENT_BINARY_DIR}/datos-sin-claves")
    file(MAKE_DIRECTORY "${empty_data_folder}")
    add_test(NAME Client.Main.ConnectWithoutKeysNamesThem
        COMMAND Main --host 127.0.0.1 --port 44405 --data "${empty_data_folder}")
    set_tests_properties(Client.Main.ConnectWithoutKeysNamesThem PROPERTIES
        PASS_REGULAR_EXPRESSION "no está Enc1.dat; no está Dec2.dat")
    # Con una carpeta de datos y sin host, las escenas (CL5.4): primero Text.bmd, como WinMain antes
    # de la carga. Una carpeta sin él lo nombra, sin abrir la ventana.
    add_test(NAME Client.Main.ScenesWithoutTheTextTableNameIt COMMAND Main --data "${empty_data_folder}" --frames 1)
    set_tests_properties(Client.Main.ScenesWithoutTheTextTableNameIt PROPERTIES
        PASS_REGULAR_EXPRESSION "no está Local.Text.bmd en .*datos-sin-claves")
    # Ningún test de Main ve las variables de quien corre CTest: sin --auto-login no se leen, y con
    # él, el de arriba las necesita sin poner.
    set_tests_properties(Client.Main.RejectsBadArguments Client.Main.RejectsBadPort Client.Main.PrintsTheHelp
        Client.Main.PrintsTheVersion Client.Main.AnUnknownOptionShowsTheUsage
        Client.Main.NamesTheMissingDataFolder Client.Main.ReadsTheDataPathInUtf8
        Client.Main.ConnectWithoutCredentialsNamesThem Client.Main.AutoLoginWithoutAServerSaysSo
        Client.Main.ConnectWithoutKeysNamesThem Client.Main.ScenesWithoutTheTextTableNameIt PROPERTIES
        ENVIRONMENT_MODIFICATION "MU_CLIENT_ACCOUNT=unset:;MU_CLIENT_PASSWORD=unset:")
    if(WIN32)
        set_tests_properties(Client.Main.RejectsBadLauncherPort PROPERTIES
            ENVIRONMENT_MODIFICATION "MU_CLIENT_ACCOUNT=unset:;MU_CLIENT_PASSWORD=unset:")
    endif()
endif()
