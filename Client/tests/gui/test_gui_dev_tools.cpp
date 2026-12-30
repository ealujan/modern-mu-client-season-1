#include "Gui/GuiDevTools.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiColors.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The skin tools of a development build: the open windows' files read again when they change, every window on Ctrl+R,
// and RmlUi's debugger on F12. The skins are written in a temporary folder, and the clock is the test's.
namespace Client::Gui
{
namespace
{
using namespace std::chrono_literals;

// The vertex colors RmlUi writes, premultiplied, red in the lowest byte.
constexpr std::uint32_t Unchecked = 0xFF00FF00;
constexpr std::uint32_t Checked = 0xFF0000FF;
constexpr std::uint32_t CheckedAfterTheSave = 0xFFFF0000;
constexpr std::uint32_t Added = 0xFF00FFFF;
constexpr std::uint32_t Cyan = 0xFFFFFF00;
constexpr std::uint32_t Magenta = 0xFFFF00FF;

// On the 640 × 480 Center canvas a dp is a pixel: the middles of the checkboxes and of the button.
constexpr glm::vec2 Marca{20.0f, 20.0f};
constexpr glm::vec2 Aceptar{50.0f, 20.0f};
constexpr glm::vec2 Otra{110.0f, 20.0f};

constexpr std::string_view Season1Estado = "skins/season1/estado.rml";
constexpr std::string_view Season1Otra = "skins/season1/otra.rml";
constexpr std::string_view Season1Style = "skins/season1/comun.rcss";
constexpr std::string_view Season1Words = "skins/season1/lang/es.po";
constexpr std::string_view Season1Spoken = "skins/season1/hablada.rml";

// The style estado.rml and otra.rml share: a checkbox is green, and `checked` when it is checked.
std::string Style(std::string_view checked)
{
    return std::format(R"(body {{ width: 200dp; height: 100dp; }}
input, button, div {{ display: block; position: absolute; top: 10dp; width: 20dp; height: 20dp; }}
#marca {{ left: 10dp; }}
#aceptar {{ left: 40dp; background-color: #808080; }}
#nuevo {{ left: 70dp; background-color: #ffff00; }}
#otra {{ left: 100dp; }}
input {{ background-color: #00ff00; }}
input:checked {{ background-color: {}; }}
)",
                       checked);
}

// The style with a color RmlUi does not know, which it warns about.
std::string BrokenStyle()
{
    return Style("rojo");
}

// estado's window: a checkbox and a button bound to the model's `aceptar`, and with `added`, a yellow box.
std::string Estado(std::string_view added = "")
{
    return std::format(R"rml(<rml>
<head><link type="text/rcss" href="comun.rcss"/></head>
<body data-model="estado">
    <input id="marca" type="checkbox"/>
    <button id="aceptar" data-event-click="aceptar()"></button>
    {}
</body>
</rml>)rml",
                       added);
}

constexpr std::string_view NewBox = R"(<div id="nuevo"></div>)";

constexpr std::string_view OtraDocument = R"(<rml>
<head><link type="text/rcss" href="comun.rcss"/></head>
<body><input id="otra" type="checkbox"/></body>
</rml>)";

constexpr std::string_view ArteDocument = R"(<rml>
<head><style>
body { width: 100dp; height: 100dp; }
#stone { display: block; width: 64dp; height: 64dp; decorator: image(Data/Interface/op1_stone.jpg); }
</style></head>
<body><div id="stone"></div></body>
</rml>)";

constexpr std::string_view PngDocument = R"(<rml>
<head><style>
body { width: 100dp; height: 100dp; }
#cuadro { display: block; width: 40dp; height: 10dp; }
</style></head>
<body><img id="cuadro" src="cuadro.png"/></body>
</rml>)";

// A square whose color is a word: cyan where no catalog translates it.
constexpr std::string_view SpokenDocument = R"rml(<rml>
<head><style>body { width: 100dp; height: 100dp; }
div { display: block; width: 20dp; height: 20dp; }</style></head>
<body data-model="estado"><div data-style-background-color="tr('#00ffff')"></div></body>
</rml>)rml";

// The catalog that translates it.
std::string WordsWith(std::string_view color)
{
    return std::format(
        "msgid \"\"\nmsgstr \"Content-Type: text/plain; charset=UTF-8\\n\"\n\nmsgid \"#00ffff\"\nmsgstr \"{}\"\n",
        color);
}

// The picture with its width only.
constexpr std::string_view WidthOnlyDocument = R"(<rml>
<head><style>
body { width: 100dp; height: 100dp; }
#cuadro { display: block; width: 40dp; }
</style></head>
<body><img id="cuadro" src="cuadro.png"/></body>
</rml>)";

// estado's document with the test skin propia's picture, which the folder may not have.
constexpr std::string_view Picture =
    R"(<img src="cuadro.png" style="position: absolute; left: 130dp; top: 10dp; width: 40dp; height: 10dp;"/>)";

// A window that links a template (a season1 template, as the guild's `s1-boton`) and draws a cyan square from it.
constexpr std::string_view TemplateDocument = R"(<rml>
<head><style>body { width: 100dp; height: 100dp; }</style>
<link type="text/template" href="plantilla.rml"/></head>
<body><div id="uno"><template src="s1-prueba"/></div></body>
</rml>)";

std::string TemplateWith(std::string_view color)
{
    return std::format(R"(<template name="s1-prueba" content="content">
<head><style>.cuadro {{ display: block; position: absolute; left: 10dp; top: 10dp; width: 20dp; height: 20dp;
background-color: {}; }}</style></head>
<body><div class="cuadro"></div><div id="content"></div></body>
</template>)",
                       color);
}

constexpr std::string_view BrokenDocument = "<rml><head></head><body data-model=\"estado\"><div></span></body></rml>";

void WriteFile(const std::filesystem::path& path, std::string_view text)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

// A save an editor makes: the new text, written a second after the file's last write, so its stamp changes.
void SaveFile(const std::filesystem::path& path, std::string_view text)
{
    const std::filesystem::file_time_type before = std::filesystem::last_write_time(path);
    WriteFile(path, text);
    std::filesystem::last_write_time(path, before + 1s);
}

class GuiDevToolsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model.Action("aceptar");
        WriteFile(m_skinsRoot.Path() / Season1Estado, Estado());
        WriteFile(m_skinsRoot.Path() / Season1Otra, OtraDocument);
        WriteFile(m_skinsRoot.Path() / Season1Style, Style("#ff0000"));
        WriteFile(m_skinsRoot.Path() / "skins/season1/arte.rml", ArteDocument);
        std::filesystem::create_directories(m_dataRoot.Path() / "Interface");
        std::filesystem::copy_file(Tests::RepoDataDir() / "Interface/op1_stone.OZJ",
                                   m_dataRoot.Path() / "Interface/op1_stone.OZJ");
    }

    void Start(std::string skin = std::string(Season1Skin))
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = m_dataRoot.Path(),
                                                .skins = m_skins,
                                                .skin = std::move(skin)},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_tools = std::make_unique<GuiDevTools>(*m_host, m_skins, m_clock, m_log);
    }

    WindowId OpenEstado()
    {
        auto window = m_host->Open("estado", m_model);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        return window.HasValue() ? window.Value() : WindowId{};
    }

    WindowId OpenDocument(std::string_view path)
    {
        auto window = m_host->OpenDocument(path);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        return window.HasValue() ? window.Value() : WindowId{};
    }

    // The window drawn alone: the colors of its vertices.
    std::set<std::uint32_t> ColorsOf(WindowId window)
    {
        Draw(window);
        std::set<std::uint32_t> colors;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
            {
                colors.insert(Tests::PackedBytesOf(vertex.color));
            }
        }
        return colors;
    }

    // Updated, then the window drawn alone into the list.
    void Draw(WindowId window)
    {
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(window, Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center),
                       m_list);
    }

    void Click(glm::vec2 pixel)
    {
        static_cast<void>(m_host->MouseMove(pixel));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, true));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, false));
    }

    void Save(std::string_view path, std::string_view text)
    {
        SaveFile(m_skinsRoot.Path() / path, text);
    }

    // A second later, the tools look at the files again.
    void PollASecondLater()
    {
        m_clock.Advance(1s);
        m_tools->Poll();
    }

    // The log's lines that have both texts.
    [[nodiscard]] std::size_t LinesWith(std::string_view text, std::string_view other) const
    {
        return static_cast<std::size_t>(std::ranges::count_if(
            m_sink.lines, [text, other](const std::string& line)
            { return line.find(text) != std::string::npos && line.find(other) != std::string::npos; }));
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    Tests::TemporaryFolder m_skinsRoot{"dev-tools-skins"};
    Tests::TemporaryFolder m_dataRoot{"dev-tools-data"};
    FolderSkinFiles m_skins{m_skinsRoot.Path()};
    // The model outlives the host's windows; the list outlives the host, and the host the tools.
    GuiModel m_model{"estado"};
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
    std::unique_ptr<GuiDevTools> m_tools;
};

TEST_F(GuiDevToolsTest, SavingTheStyleKeepsTheWindowsState)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenEstado();
    Draw(window);
    Click(Marca);
    ASSERT_TRUE(ColorsOf(window).contains(Checked));
    m_tools->Poll();

    Save(Season1Style, Style("#0000ff"));
    PollASecondLater();

    const std::set<std::uint32_t> colors = ColorsOf(window);
    EXPECT_TRUE(colors.contains(CheckedAfterTheSave));
    EXPECT_FALSE(colors.contains(Checked));
    EXPECT_FALSE(colors.contains(Unchecked));
}

TEST_F(GuiDevToolsTest, SavingTheDocumentReopensIt)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenEstado();
    Draw(window);
    Click(Marca);
    ASSERT_TRUE(ColorsOf(window).contains(Checked));
    m_tools->Poll();

    Save(Season1Estado, Estado(NewBox));
    PollASecondLater();

    const std::set<std::uint32_t> colors = ColorsOf(window);
    EXPECT_TRUE(colors.contains(Added));
    EXPECT_TRUE(colors.contains(Unchecked));
    EXPECT_FALSE(colors.contains(Checked));
    // With the same model: its button still asks for `aceptar`.
    Click(Aceptar);
    EXPECT_EQ(m_model.TakeActions(), (std::vector<GuiAction>{{.name = "aceptar", .arguments = {}}}));
}

TEST_F(GuiDevToolsTest, CtrlRReloadsEveryOpenWindow)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId estado = OpenEstado();
    const WindowId otra = OpenDocument(Season1Otra);
    Draw(estado);
    Draw(otra);
    Click(Marca);
    Click(Otra);
    ASSERT_TRUE(ColorsOf(estado).contains(Checked));
    ASSERT_TRUE(ColorsOf(otra).contains(Checked));

    m_tools->ReloadAll();

    for (const WindowId window : {estado, otra})
    {
        const std::set<std::uint32_t> colors = ColorsOf(window);
        EXPECT_TRUE(colors.contains(Unchecked));
        EXPECT_FALSE(colors.contains(Checked));
    }
}

TEST_F(GuiDevToolsTest, AStyleTwoWindowsShareReloadsInBoth)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId estado = OpenEstado();
    const WindowId otra = OpenDocument(Season1Otra);
    Draw(estado);
    Draw(otra);
    Click(Marca);
    Click(Otra);
    m_tools->Poll();

    Save(Season1Style, Style("#0000ff"));
    PollASecondLater();

    EXPECT_TRUE(ColorsOf(estado).contains(CheckedAfterTheSave));
    EXPECT_TRUE(ColorsOf(otra).contains(CheckedAfterTheSave));
}

// A template a window links is a file the tools watch: saved, its window shows the new one (the guild's templates are
// the file the skin's author edits once for every window that uses it).
TEST_F(GuiDevToolsTest, ASavedTemplateReloadsItsWindows)
{
    WriteFile(m_skinsRoot.Path() / "skins/season1/plantilla.rml", TemplateWith("#00ffff"));
    WriteFile(m_skinsRoot.Path() / "skins/season1/con-plantilla.rml", TemplateDocument);
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenDocument("skins/season1/con-plantilla.rml");
    ASSERT_TRUE(ColorsOf(window).contains(Cyan));
    m_tools->Poll();

    Save("skins/season1/plantilla.rml", TemplateWith("#ff00ff"));
    PollASecondLater();

    const std::set<std::uint32_t> colors = ColorsOf(window);
    EXPECT_TRUE(colors.contains(Magenta));
    EXPECT_FALSE(colors.contains(Cyan));
}

// The skin's words in the player's language, read again as its documents are.
class GuiDevToolsWordsTest : public GuiDevToolsTest
{
protected:
    void SetUp() override
    {
        GuiDevToolsTest::SetUp();
        WriteFile(m_skinsRoot.Path() / Season1Spoken, SpokenDocument);
    }

    WindowId OpenSpoken()
    {
        auto window = m_host->Open("hablada", m_model);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        return window.HasValue() ? window.Value() : WindowId{};
    }
};

TEST_F(GuiDevToolsWordsTest, SavingTheWordsShowsThemInTheOpenWindows)
{
    WriteFile(m_skinsRoot.Path() / Season1Words, WordsWith("#ff00ff"));
    ASSERT_NO_FATAL_FAILURE(Start());
    m_host->SetLanguage("es");
    const WindowId window = OpenSpoken();
    ASSERT_TRUE(ColorsOf(window).contains(Magenta));
    m_tools->Poll();

    Save(Season1Words, WordsWith("#ffff00"));
    PollASecondLater();

    EXPECT_EQ(ColorsOf(window), (std::set{Added}));
}

TEST_F(GuiDevToolsWordsTest, WordsAddedLaterAreRead)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    m_host->SetLanguage("es");
    const WindowId window = OpenSpoken();
    ASSERT_TRUE(ColorsOf(window).contains(Cyan));
    m_tools->Poll();

    WriteFile(m_skinsRoot.Path() / Season1Words, WordsWith("#ff00ff"));
    PollASecondLater();

    EXPECT_EQ(ColorsOf(window), (std::set{Magenta}));
}

TEST_F(GuiDevToolsWordsTest, CtrlRReadsTheWordsAgain)
{
    WriteFile(m_skinsRoot.Path() / Season1Words, WordsWith("#ff00ff"));
    ASSERT_NO_FATAL_FAILURE(Start());
    m_host->SetLanguage("es");
    const WindowId window = OpenSpoken();
    ASSERT_TRUE(ColorsOf(window).contains(Magenta));

    Save(Season1Words, WordsWith("#ffff00"));
    m_tools->ReloadAll();

    EXPECT_EQ(ColorsOf(window), (std::set{Added}));
}

// The skin's own first, then season1's for the words it lacks.
TEST_F(GuiDevToolsWordsTest, TheWordFilesAreTheSkinsAndSeason1s)
{
    WriteFile(m_skinsRoot.Path() / "skins/propia/otra.rml", OtraDocument);
    ASSERT_NO_FATAL_FAILURE(Start("propia"));

    m_host->SetLanguage("es");

    EXPECT_EQ(m_host->WordFiles(), (std::vector<std::string>{"skins/propia/lang/es.po", std::string(Season1Words)}));
}

TEST_F(GuiDevToolsTest, SavingTheArtReloadsIt)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenDocument("skins/season1/arte.rml");
    Draw(window);
    ASSERT_EQ(m_store.loadCalls, 1);
    m_tools->Poll();

    const std::filesystem::path art = m_dataRoot.Path() / "Interface/op1_stone.OZJ";
    std::filesystem::last_write_time(art, std::filesystem::last_write_time(art) + 1s);
    PollASecondLater();
    Draw(window);

    EXPECT_EQ(m_store.loadCalls, 2);
    ASSERT_EQ(m_list.Commands().size(), 1u);
    const std::optional<Render::TextureSlot> texture = m_list.Commands().front().texture;
    ASSERT_TRUE(texture.has_value());
    EXPECT_TRUE(m_store.Find(*texture).has_value());
}

TEST_F(GuiDevToolsTest, SavingASkinsPngReloadsIt)
{
    WriteFile(m_skinsRoot.Path() / "skins/season1/png.rml", PngDocument);
    std::filesystem::copy_file(std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins/propia/cuadro.png",
                               m_skinsRoot.Path() / "skins/season1/cuadro.png");
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenDocument("skins/season1/png.rml");
    Draw(window);
    ASSERT_EQ(m_store.loadCalls, 1);
    m_tools->Poll();

    const std::filesystem::path art = m_skinsRoot.Path() / "skins/season1/cuadro.png";
    std::filesystem::last_write_time(art, std::filesystem::last_write_time(art) + 1s);
    PollASecondLater();
    Draw(window);

    EXPECT_EQ(m_store.loadCalls, 2);
}

TEST_F(GuiDevToolsTest, TheFilesAreLookedAtOnceASecond)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenEstado();
    Draw(window);
    Click(Marca);
    m_tools->Poll();
    Save(Season1Style, Style("#0000ff"));

    m_clock.Advance(500ms);
    m_tools->Poll();
    const bool before = ColorsOf(window).contains(CheckedAfterTheSave);
    m_clock.Advance(500ms);
    m_tools->Poll();

    EXPECT_FALSE(before);
    EXPECT_TRUE(ColorsOf(window).contains(CheckedAfterTheSave));
}

TEST_F(GuiDevToolsTest, ABrokenSaveOpensSeason1AndItsFixTheSkinAgain)
{
    const std::filesystem::path mia = m_skinsRoot.Path() / "skins/mia";
    WriteFile(mia / "estado.rml", Estado(NewBox));
    WriteFile(mia / "comun.rcss", Style("#ff0000"));
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_TRUE(ColorsOf(window).contains(Added));
    m_tools->Poll();

    Save("skins/mia/estado.rml", BrokenDocument);
    PollASecondLater();
    const bool season1 = !ColorsOf(window).contains(Added);
    Save("skins/mia/estado.rml", Estado(NewBox));
    PollASecondLater();

    EXPECT_TRUE(season1);
    EXPECT_EQ(LinesWith("skins/mia/estado.rml", Season1Estado), 1u);
    EXPECT_TRUE(ColorsOf(window).contains(Added));
}

TEST_F(GuiDevToolsTest, MendingTheStyleOfAWindowOnSeason1BringsItsSkinBack)
{
    const std::filesystem::path mia = m_skinsRoot.Path() / "skins/mia";
    WriteFile(mia / "estado.rml", Estado(NewBox));
    WriteFile(mia / "comun.rcss", BrokenStyle());
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_FALSE(ColorsOf(window).contains(Added));
    m_tools->Poll();

    Save("skins/mia/comun.rcss", Style("#ff0000"));
    PollASecondLater();

    EXPECT_TRUE(ColorsOf(window).contains(Added));
    EXPECT_EQ(LinesWith("skins/mia/comun.rcss", "the window reopens"), 1u);
}

TEST_F(GuiDevToolsTest, AStyleSavedBrokenOpensSeason1)
{
    const std::filesystem::path mia = m_skinsRoot.Path() / "skins/mia";
    WriteFile(mia / "estado.rml", Estado(NewBox));
    WriteFile(mia / "comun.rcss", Style("#ff0000"));
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_TRUE(ColorsOf(window).contains(Added));
    m_tools->Poll();

    Save("skins/mia/comun.rcss", BrokenStyle());
    PollASecondLater();

    EXPECT_FALSE(ColorsOf(window).contains(Added));
    EXPECT_EQ(LinesWith("skins/mia/estado.rml", Season1Estado), 1u);
}

TEST_F(GuiDevToolsTest, F12ShowsAndHidesTheDebugger)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenEstado();
    Draw(window);
    const std::size_t alone = m_list.Commands().size();

    m_tools->ToggleDebugger();
    Draw(window);
    const std::size_t shown = m_list.Commands().size();
    m_tools->ToggleDebugger();
    Draw(window);

    EXPECT_GT(shown, alone);
    EXPECT_EQ(m_list.Commands().size(), alone);
}

// The cursor's window is drawn last in every frame: without its mark, F12 would never reach another one.
TEST_F(GuiDevToolsTest, F12PassesOverAWindowTheDebuggerNeverShowsIn)
{
    WriteFile(m_skinsRoot.Path() / "skins/season1/encima.rml",
              R"(<rml><head><link type="text/rcss" href="comun.rcss"/></head>)"
              R"(<body style="pointer-events: none"><div style="left: 10dp; background-color: #00ffff;"></div>)"
              R"(</body></rml>)");
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId under = OpenEstado();
    GuiModel model{"encima"};
    const std::array<std::string_view, 1> documents{"encima"};
    const auto over = m_host->OpenSet(documents, model, GuiInput::Passes, GuiUnits::Reference, GuiDebugging::Never);
    ASSERT_TRUE(over.HasValue()) << over.Error();
    Draw(under);
    const std::size_t underAlone = m_list.Commands().size();
    Draw(over.Value().front());
    const std::size_t overAlone = m_list.Commands().size();
    m_tools->ReloadAll(); // A window keeps its mark when its document is read again.

    m_tools->ToggleDebugger();
    Draw(under);
    const std::size_t underShown = m_list.Commands().size();
    Draw(over.Value().front());

    EXPECT_GT(underShown, underAlone);
    EXPECT_EQ(m_list.Commands().size(), overAlone);
}

TEST_F(GuiDevToolsTest, TheDebuggerMovesToTheNextWindowWhenItsWindowCloses)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId estado = OpenEstado();
    const WindowId otra = OpenDocument(Season1Otra);
    Draw(estado);
    const std::size_t alone = m_list.Commands().size();
    Draw(otra);
    m_tools->ToggleDebugger();

    m_host->Close(otra);
    m_tools->ToggleDebugger();
    Draw(estado);

    EXPECT_GT(m_list.Commands().size(), alone);
}

TEST_F(GuiDevToolsTest, AReopenedWindowKeepsTheDebuggerItShows)
{
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenEstado();
    Draw(window);
    m_tools->ToggleDebugger();
    m_tools->Poll();

    Save(Season1Estado, Estado(NewBox));
    PollASecondLater();
    Draw(window);
    const std::size_t shown = m_list.Commands().size();
    m_tools->ToggleDebugger();
    Draw(window);

    EXPECT_GT(shown, m_list.Commands().size());
}

// A skin "mia" whose estado shows its own cuadro.png.
class GuiDevToolsPictureTest : public GuiDevToolsTest
{
protected:
    void SetUp() override
    {
        GuiDevToolsTest::SetUp();
        WriteFile(Mia() / "estado.rml", Estado(std::format("{}{}", NewBox, Picture)));
        WriteFile(Mia() / "comun.rcss", Style("#ff0000"));
    }

    [[nodiscard]] std::filesystem::path Mia() const
    {
        return m_skinsRoot.Path() / "skins/mia";
    }

    static std::filesystem::path GoodPicture()
    {
        return std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins/propia/cuadro.png";
    }

    // Whether the window draws with the 4 x 1 picture.
    bool DrawsThePicture(WindowId window)
    {
        return PictureSize(window).has_value();
    }

    // The width and height the window draws the 4 x 1 picture at; none if it does not draw it.
    std::optional<glm::vec2> PictureSize(WindowId window)
    {
        Draw(window);
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            const auto texture = command.texture.has_value() ? m_store.Find(*command.texture) : std::nullopt;
            if (!texture.has_value() || texture->texture.textureWidth != 4 || texture->texture.textureHeight != 1)
            {
                continue;
            }
            glm::vec2 lowest(m_list.Vertices(command.mesh).front().position);
            glm::vec2 highest = lowest;
            for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
            {
                lowest = glm::min(lowest, glm::vec2(vertex.position));
                highest = glm::max(highest, glm::vec2(vertex.position));
            }
            return highest - lowest;
        }
        return std::nullopt;
    }
};

TEST_F(GuiDevToolsPictureTest, APictureAddedLaterIsReadOnCtrlR)
{
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_FALSE(ColorsOf(window).contains(Added));
    std::filesystem::copy_file(GoodPicture(), Mia() / "cuadro.png");

    m_tools->ReloadAll();

    EXPECT_TRUE(ColorsOf(window).contains(Added));
    EXPECT_TRUE(DrawsThePicture(window));
}

TEST_F(GuiDevToolsPictureTest, APictureSavedBrokenAndThenWellComesBack)
{
    std::filesystem::copy_file(GoodPicture(), Mia() / "cuadro.png");
    std::ifstream file(GoodPicture(), std::ios::binary);
    const std::string good{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_TRUE(DrawsThePicture(window));
    m_tools->Poll();

    Save("skins/mia/cuadro.png", "half a picture");
    PollASecondLater();
    const bool broken = !DrawsThePicture(window);
    Save("skins/mia/cuadro.png", good);
    PollASecondLater();

    EXPECT_TRUE(broken);
    EXPECT_TRUE(DrawsThePicture(window));
}

TEST_F(GuiDevToolsPictureTest, APictureStillMissingOpensSeason1AgainAndSaysSo)
{
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_EQ(LinesWith("skins/mia/estado.rml", Season1Estado), 1u);

    m_tools->ReloadAll();

    EXPECT_FALSE(ColorsOf(window).contains(Added));
    EXPECT_EQ(LinesWith("skins/mia/estado.rml", Season1Estado), 2u);
}

TEST_F(GuiDevToolsPictureTest, APictureAddedLaterBringsTheSkinBack)
{
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId window = OpenEstado();
    ASSERT_FALSE(ColorsOf(window).contains(Added));
    m_tools->Poll();

    std::filesystem::copy_file(GoodPicture(), Mia() / "cuadro.png");
    PollASecondLater();

    EXPECT_TRUE(ColorsOf(window).contains(Added));
    EXPECT_TRUE(DrawsThePicture(window));
}

// Two windows that lack the same picture: the engine keeps one owner of each source, the last that asked.
TEST_F(GuiDevToolsPictureTest, APictureSeveralFallenWindowsLackBringsThemAllBack)
{
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId first = OpenEstado();
    const WindowId second = OpenEstado();
    m_tools->Poll();

    std::filesystem::copy_file(GoodPicture(), Mia() / "cuadro.png");
    PollASecondLater();

    EXPECT_TRUE(DrawsThePicture(first));
    EXPECT_TRUE(DrawsThePicture(second));
}

TEST_F(GuiDevToolsPictureTest, APictureAClosedWindowAskedForLastStillBringsTheOtherBack)
{
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const WindowId first = OpenEstado();
    m_host->Close(OpenEstado());
    m_tools->Poll();

    std::filesystem::copy_file(GoodPicture(), Mia() / "cuadro.png");
    PollASecondLater();

    EXPECT_TRUE(DrawsThePicture(first));
}

// A window that stays open (a document opened by its path) with a picture that takes its height from the PNG.
TEST_F(GuiDevToolsPictureTest, APictureAddedLaterTakesItsSizeFromThePng)
{
    WriteFile(m_skinsRoot.Path() / "skins/season1/png.rml", WidthOnlyDocument);
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenDocument("skins/season1/png.rml");
    Draw(window);
    m_tools->Poll();

    std::filesystem::copy_file(GoodPicture(), m_skinsRoot.Path() / "skins/season1/cuadro.png");
    PollASecondLater();

    EXPECT_EQ(PictureSize(window), (glm::vec2{40.0f, 10.0f}));
}

TEST_F(GuiDevToolsPictureTest, AMendedPictureIsNotReadAgainByTheNextWindow)
{
    WriteFile(m_skinsRoot.Path() / "skins/season1/png.rml", PngDocument);
    ASSERT_NO_FATAL_FAILURE(Start());
    const WindowId window = OpenDocument("skins/season1/png.rml");
    Draw(window);
    m_tools->Poll();
    std::filesystem::copy_file(GoodPicture(), m_skinsRoot.Path() / "skins/season1/cuadro.png");
    PollASecondLater();
    ASSERT_TRUE(DrawsThePicture(window));
    const int loads = m_store.loadCalls;

    static_cast<void>(OpenDocument(Season1Otra));

    ASSERT_TRUE(DrawsThePicture(window));
    EXPECT_EQ(m_store.loadCalls, loads);
}

// A capa document of the skin, its zone `top` dp down, that draws `picture` of its own folder.
std::string CapaWithPicture(std::string_view picture, int top)
{
    return std::format(R"rml(<rml>
<head><link type="text/rcss" href="capas.rcss"/></head>
<body data-model="capas"><img src="{}"/><div style="left: 30dp; top: {}dp;" mu-zone="capa"></div></body>
</rml>)rml",
                       picture, top);
}

// A capa document with its zone `top` dp down, and no picture.
std::string CapaWithZone(int top)
{
    return std::format(R"rml(<rml>
<head><link type="text/rcss" href="capas.rcss"/></head>
<body data-model="capas"><div style="left: 30dp; top: {}dp;" mu-zone="capa"></div></body>
</rml>)rml",
                       top);
}

// The test skins' capa windows (data/skins), a set of three that passes every press. rota's capa-1 is a syntax error,
// so its set is season1's; parcial's capa-2 is at (30, 40) dp and season1's at (30, 10).
class GuiDevToolsSetTest : public GuiDevToolsTest
{
protected:
    static constexpr std::array<std::string_view, 3> Capas{"capa-1", "capa-2", "capa-3"};
    static constexpr glm::vec2 Season1sCapa2{35.0f, 15.0f};
    static constexpr glm::vec2 SkinsCapa2{35.0f, 45.0f};

    void SetUp() override
    {
        GuiDevToolsTest::SetUp();
        m_capas.Zone("capa");
        std::filesystem::copy(std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins", m_skinsRoot.Path() / "skins",
                              std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing);
    }

    std::vector<WindowId> OpenCapas()
    {
        auto set = m_host->OpenSet(Capas, m_capas, GuiInput::Passes);
        EXPECT_TRUE(set.HasValue()) << (set.HasValue() ? "" : set.Error());
        return set.HasValue() ? set.Value() : std::vector<WindowId>{};
    }

    // Whether the mouse at `pixel` is in the zone of the window.
    bool InCapa(WindowId window, glm::vec2 pixel)
    {
        m_host->Update();
        m_host->Render(window, Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center),
                       m_list);
        static_cast<void>(m_host->MouseMove(pixel));
        return m_host->InZone(window, "capa");
    }

    GuiModel m_capas{"capas"};
};

TEST_F(GuiDevToolsSetTest, MendingAMemberBringsTheSetBack)
{
    ASSERT_NO_FATAL_FAILURE(Start("rota"));
    const std::vector<WindowId> set = OpenCapas();
    ASSERT_EQ(set.size(), 3u);
    ASSERT_TRUE(InCapa(set[1], Season1sCapa2));
    m_tools->Poll();

    Save("skins/rota/capa-1.rml",
         std::string_view(R"(<rml><head><link type="text/rcss" href="capas.rcss"/></head>)"
                          R"(<body data-model="capas"><div mu-zone="capa"></div></body></rml>)"));
    PollASecondLater();

    EXPECT_TRUE(InCapa(set[1], SkinsCapa2));
    EXPECT_FALSE(InCapa(set[1], Season1sCapa2));
}

// The set stops at its first member that fails, so the next member's picture is first asked for in a reopen: a look
// between the two pictures still has to see the second one arrive.
TEST_F(GuiDevToolsSetTest, APictureAddedAfterTheOthersBringsTheSetBack)
{
    const std::filesystem::path mia = m_skinsRoot.Path() / "skins/mia";
    std::filesystem::copy(m_skinsRoot.Path() / "skins/parcial", mia, std::filesystem::copy_options::recursive);
    WriteFile(mia / "capa-1.rml", CapaWithPicture("a.png", 10));
    WriteFile(mia / "capa-2.rml", CapaWithPicture("b.png", 40));
    const std::filesystem::path picture = std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins/propia/cuadro.png";
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const std::vector<WindowId> set = OpenCapas();
    ASSERT_EQ(set.size(), 3u);
    ASSERT_TRUE(InCapa(set[1], Season1sCapa2));
    m_tools->Poll();

    std::filesystem::copy_file(picture, mia / "a.png");
    PollASecondLater();
    ASSERT_TRUE(InCapa(set[1], Season1sCapa2));
    std::filesystem::copy_file(picture, mia / "b.png");
    PollASecondLater();

    EXPECT_TRUE(InCapa(set[1], SkinsCapa2));
    const std::size_t reopens = LinesWith("changed", "reopens");
    PollASecondLater();
    EXPECT_EQ(LinesWith("changed", "reopens"), reopens) << "a set that is back does not reopen again";
}

// A set that falls back warns once each time it loads, so the warnings count its loads. Every member reopens for
// Ctrl+R, and Reopen of one opens them all.
TEST_F(GuiDevToolsSetTest, CtrlRLoadsASetOnce)
{
    ASSERT_NO_FATAL_FAILURE(Start("rota"));
    ASSERT_EQ(OpenCapas().size(), 3u);
    ASSERT_EQ(LinesWith("open instead of skin", "rota"), 1u);

    m_tools->ReloadAll();

    EXPECT_EQ(LinesWith("open instead of skin", "rota"), 2u);
    m_tools->ReloadAll();
    EXPECT_EQ(LinesWith("open instead of skin", "rota"), 3u) << "and once more the next time";
}

// Every member reads the style sheet.
TEST_F(GuiDevToolsSetTest, ASavedFileOfTheWholeSetLoadsItOnce)
{
    ASSERT_NO_FATAL_FAILURE(Start("rota"));
    ASSERT_EQ(OpenCapas().size(), 3u);
    m_tools->Poll();

    Save("skins/season1/capas.rcss", "body { width: 200dp; height: 100dp; }\n"
                                     "div { display: block; position: absolute; width: 10dp; height: 10dp; }\n");
    PollASecondLater();

    EXPECT_EQ(LinesWith("open instead of skin", "rota"), 2u);
}

// The set stops at its first member that fails, so the next member's document is first read in a reopen: mended before
// the next look, it still has to be seen as changed.
TEST_F(GuiDevToolsSetTest, ADocumentMendedBeforeTheNextLookBringsTheSetBack)
{
    const std::filesystem::path mia = m_skinsRoot.Path() / "skins/mia";
    std::filesystem::copy(m_skinsRoot.Path() / "skins/parcial", mia, std::filesystem::copy_options::recursive);
    WriteFile(mia / "capa-1.rml", BrokenDocument);
    WriteFile(mia / "capa-2.rml", BrokenDocument);
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const std::vector<WindowId> set = OpenCapas();
    ASSERT_EQ(set.size(), 3u);
    m_tools->Poll();
    Save("skins/mia/capa-1.rml", CapaWithZone(10));
    PollASecondLater();
    ASSERT_TRUE(InCapa(set[1], Season1sCapa2));

    Save("skins/mia/capa-2.rml", CapaWithZone(40));
    PollASecondLater();

    EXPECT_TRUE(InCapa(set[1], SkinsCapa2));
}

TEST_F(GuiDevToolsSetTest, AStyleThatLetsTheMouseInTakesTheSetToSeason1)
{
    const std::filesystem::path skins = m_skinsRoot.Path() / "skins";
    std::filesystem::copy(skins / "parcial", skins / "mia", std::filesystem::copy_options::recursive);
    ASSERT_NO_FATAL_FAILURE(Start("mia"));
    const std::vector<WindowId> set = OpenCapas();
    ASSERT_EQ(set.size(), 3u);
    ASSERT_TRUE(InCapa(set[1], SkinsCapa2));
    m_tools->Poll();

    Save("skins/mia/capas.rcss", "body { width: 200dp; height: 100dp; pointer-events: none; }\n"
                                 "div { display: block; position: absolute; width: 10dp; height: 10dp; }\n"
                                 "div { pointer-events: auto; }\n");
    PollASecondLater();

    EXPECT_TRUE(InCapa(set[1], Season1sCapa2));
    EXPECT_FALSE(InCapa(set[1], SkinsCapa2));
    EXPECT_EQ(LinesWith("skins/mia/capas.rcss", "pointer-events"), 1u);
}
} // namespace
} // namespace Client::Gui
