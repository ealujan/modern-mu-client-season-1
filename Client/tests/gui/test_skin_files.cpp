#include "Gui/SkinFiles.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Main/EmbeddedSkins.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// The middle of season1's prueba.rml button on the 640 × 480 Center canvas, where a dp is a pixel.
constexpr glm::vec2 Aceptar{80.0f, 25.0f};
constexpr std::string_view Season1Prueba = "skins/season1/prueba.rml";
// A closing tag that does not match: what rota's prueba.rml has.
constexpr std::string_view BrokenDocument = "<rml><head></head><body data-model=\"prueba\"><div></span></body></rml>";

void WriteFile(const std::filesystem::path& path, std::string_view text)
{
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

class FolderSkinFilesTest : public ::testing::Test
{
protected:
    void Write(std::string_view relative, std::string_view text)
    {
        WriteFile(m_root.Path() / relative, text);
    }

    Tests::TemporaryFolder m_root{"skin-files"};
    FolderSkinFiles m_files{m_root.Path()};
};

TEST_F(FolderSkinFilesTest, ReadsAFileByItsPathInTheFolder)
{
    Write("skins/season1/plain.rml", "<rml/>");

    EXPECT_EQ(m_files.Read("skins/season1/plain.rml"), std::optional<std::string>("<rml/>"));
}

TEST_F(FolderSkinFilesTest, AMissingFileReadsNothing)
{
    EXPECT_FALSE(m_files.Read("skins/season1/missing.rml").has_value());
    EXPECT_FALSE(m_files.Stamp("skins/season1/missing.rml").has_value());
}

TEST_F(FolderSkinFilesTest, APathOutsideTheFolderReadsNothing)
{
    Write("inside.rml", "<rml/>");
    const std::filesystem::path absolute = m_root.Path() / "inside.rml";

    EXPECT_FALSE(m_files.Read("../inside.rml").has_value());
    EXPECT_FALSE(m_files.Read("skins/../../inside.rml").has_value());
    EXPECT_FALSE(m_files.Read(absolute.string()).has_value());
}

TEST_F(FolderSkinFilesTest, TheStampChangesWithTheFile)
{
    Write("plain.rml", "<rml/>");
    const std::filesystem::path path = m_root.Path() / "plain.rml";
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(path);
    const std::optional<std::int64_t> before = m_files.Stamp("plain.rml");

    std::filesystem::last_write_time(path, written + std::chrono::seconds(1));

    ASSERT_TRUE(before.has_value());
    EXPECT_NE(m_files.Stamp("plain.rml"), before);
}

TEST_F(FolderSkinFilesTest, ASkinIsAFolderOfTheSkins)
{
    Write("skins/mia/estado.rml", "<rml/>");

    EXPECT_TRUE(HasSkin(m_files, "mia"));
    EXPECT_FALSE(HasSkin(m_files, "otra"));
    EXPECT_FALSE(m_files.HasFolder("skins/mia/estado.rml"));
    EXPECT_FALSE(m_files.HasFolder("../skins"));
}

TEST(EmbeddedSkinFilesTest, EmbeddedFilesReadLikeTheFolder)
{
    const FolderSkinFiles folder{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    const EmbeddedSkinFiles embedded{Main::EmbeddedSkins()};
    std::vector<std::string> paths;

    for (const EmbeddedFile& file : Main::EmbeddedSkins())
    {
        paths.emplace_back(file.path);
        const std::optional<std::string> bytes = embedded.Read(file.path);
        ASSERT_TRUE(bytes.has_value()) << file.path;
        EXPECT_EQ(bytes, folder.Read(file.path)) << file.path;
        EXPECT_TRUE(embedded.Stamp(file.path).has_value()) << file.path;
    }

    std::ranges::sort(paths);
    EXPECT_EQ(paths, (std::vector<std::string>{
                         "skins/ajena/prueba.rml", "skins/ajena/zonas.rml", "skins/rota/capa-1.rml",
                         "skins/rota/capa-2.rml", "skins/rota/capas.rcss", "skins/rota/prueba.rml",
                         "skins/season1/capa-1.rml", "skins/season1/capa-2.rml", "skins/season1/capa-3.rml",
                         "skins/season1/capas.rcss", "skins/season1/escribe.rml", "skins/season1/exacto.rml",
                         "skins/season1/lista.rml", "skins/season1/prueba.rml", "skins/season1/registros.rml",
                         "skins/season1/zonas-lista.rml", "skins/season1/zonas.rml"}));
}

TEST(EmbeddedSkinFilesTest, ASkinIsAFolderOfTheTablesFiles)
{
    const EmbeddedSkinFiles embedded{Main::EmbeddedSkins()};

    EXPECT_TRUE(HasSkin(embedded, "rota"));
    EXPECT_FALSE(HasSkin(embedded, "rot"));
    EXPECT_FALSE(HasSkin(embedded, "mia"));
    EXPECT_FALSE(embedded.HasFolder("skins/rota/prueba.rml"));
}

TEST(EmbeddedSkinFilesTest, AFileTheTableLacksReadsNothing)
{
    const EmbeddedSkinFiles embedded{Main::EmbeddedSkins()};

    EXPECT_FALSE(embedded.Read("skins/season1/missing.rml").has_value());
    EXPECT_FALSE(embedded.Stamp("skins/season1/missing.rml").has_value());
}

// The test skins of data/skins: season1's prueba.rml, a button bound to `aceptar` and a text bound to `vida`; rota's, a
// syntax error; ajena's, a field the model lacks (and its zonas.rml, a zone).
class SkinFallbackTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model.Bind("vida", &m_vida);
        m_model.Action("aceptar");
    }

    // prueba's window of `skin`, opened and drawn once on the 640 × 480 Center canvas.
    Core::Expected<WindowId, std::string> OpenIn(std::string_view skin, const ISkinFiles& skins)
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = skins,
                                                .skin = std::string(skin)},
                                    Render::ReferenceScreen);
        if (!host.HasValue())
        {
            return Core::Unexpected(host.Error());
        }
        m_host = std::move(host).Value();
        auto window = m_host->Open("prueba", m_model);
        if (window.HasValue())
        {
            m_host->Update();
            m_host->Render(window.Value(),
                           Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center),
                           m_list);
        }
        return window;
    }

    // A click on season1's button reaches the model: season1's document is the one open.
    [[nodiscard]] bool Season1sButtonWorks()
    {
        static_cast<void>(m_host->MouseMove(Aceptar));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, true));
        static_cast<void>(m_host->MouseButton(Input::MouseButton::Left, false));
        return m_model.TakeActions() == std::vector<GuiAction>{{.name = "aceptar", .arguments = {}}};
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
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Tests::TemporaryFolder m_brokenFolder{"broken-skins"};
    FolderSkinFiles m_brokenSkins{m_brokenFolder.Path()};
    // The model and its variable outlive the host's windows; the list outlives the host.
    int m_vida = 10;
    GuiModel m_model{"prueba"};
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

TEST_F(SkinFallbackTest, ASkinWithoutTheWindowFallsBackToSeason1)
{
    EXPECT_EQ(DocumentPath(m_skins, "rota", "prueba"), "skins/rota/prueba.rml");
    EXPECT_EQ(DocumentPath(m_skins, "vacia", "prueba"), Season1Prueba);

    const auto window = OpenIn("vacia", m_skins);

    ASSERT_TRUE(window.HasValue()) << window.Error();
    EXPECT_TRUE(Season1sButtonWorks());
    // Not an error: a skin may bring only some windows.
    EXPECT_EQ(LinesWith("vacia", "prueba"), 0u);
}

TEST_F(SkinFallbackTest, ABrokenDocumentFallsBackToSeason1)
{
    const auto window = OpenIn("rota", m_skins);

    ASSERT_TRUE(window.HasValue()) << window.Error();
    EXPECT_TRUE(Season1sButtonWorks());
    EXPECT_EQ(LinesWith("skins/rota/prueba.rml", Season1Prueba), 1u);
}

TEST_F(SkinFallbackTest, AnUnknownFieldIsAContractError)
{
    const auto window = OpenIn("ajena", m_skins);

    ASSERT_TRUE(window.HasValue()) << window.Error();
    EXPECT_TRUE(Season1sButtonWorks());
    EXPECT_EQ(LinesWith("skins/ajena/prueba.rml", "nada"), 1u);
}

TEST_F(SkinFallbackTest, WhenSeason1sDocumentFailsTooOpenIsTheError)
{
    WriteFile(m_brokenFolder.Path() / "skins/rota/prueba.rml", BrokenDocument);
    WriteFile(m_brokenFolder.Path() / Season1Prueba, BrokenDocument);

    const auto window = OpenIn("rota", m_brokenSkins);

    ASSERT_FALSE(window.HasValue());
    EXPECT_NE(window.Error().find(Season1Prueba), std::string::npos) << window.Error();
}

// The test skins' capa-1, capa-2 and capa-3 (a window of the game drawn at three points of the frame, as the bar is):
// season1's three boxes are at (10, 10), (30, 10) and (50, 10) dp; parcial brings capa-2 at (30, 40); rota's capa-1 is
// a syntax error and its capa-2 is at (30, 40); toma's capa-2 has a div that takes the mouse.
class SkinSetTest : public ::testing::Test
{
protected:
    static constexpr std::array<std::string_view, 3> Capas{"capa-1", "capa-2", "capa-3"};
    static constexpr glm::vec2 Capa1At{15.0f, 15.0f};
    static constexpr glm::vec2 Capa2At{35.0f, 15.0f};
    static constexpr glm::vec2 Capa3At{55.0f, 15.0f};
    static constexpr glm::vec2 Capa2Moved{35.0f, 45.0f};

    void SetUp() override
    {
        m_model.Zone("capa");
        m_model.Bind("flag", &m_flag);
    }

    // The three windows of `skin`, opened as a set that passes every press unless `input` says otherwise.
    Core::Expected<std::vector<WindowId>, std::string> OpenIn(std::string_view skin, const ISkinFiles& skins,
                                                              GuiInput input = GuiInput::Passes)
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = skins,
                                                .skin = std::string(skin)},
                                    Render::ReferenceScreen);
        if (!host.HasValue())
        {
            return Core::Unexpected(host.Error());
        }
        m_host = std::move(host).Value();
        auto set = m_host->OpenSet(Capas, m_model, input);
        if (set.HasValue())
        {
            m_host->Update();
        }
        return set;
    }

    [[nodiscard]] static Render::CanvasTransform Center()
    {
        return Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center);
    }

    // The commands the window draws on the 640 × 480 Center canvas, where a dp is a pixel.
    [[nodiscard]] std::size_t CommandsOf(WindowId window)
    {
        m_list.ClearCommands();
        m_host->Render(window, Center(), m_list);
        return m_list.Commands().size();
    }

    // Whether the mouse at `pixel` is in the window's zone.
    [[nodiscard]] bool InCapa(WindowId window, glm::vec2 pixel)
    {
        static_cast<void>(m_host->MouseMove(pixel));
        return m_host->InZone(window, "capa");
    }

    [[nodiscard]] std::size_t WarningsWith(std::string_view text) const
    {
        std::size_t count = 0;
        for (std::size_t line = 0; line < m_sink.lines.size(); ++line)
        {
            if (m_sink.levels[line] == Core::LogLevel::Warning && m_sink.lines[line].find(text) != std::string::npos)
            {
                ++count;
            }
        }
        return count;
    }

    [[nodiscard]] std::size_t Warnings() const
    {
        return static_cast<std::size_t>(std::ranges::count(m_sink.levels, Core::LogLevel::Warning));
    }

    // Season1's set: every window is its box, at its place.
    void ExpectSeason1sSet(const std::vector<WindowId>& set)
    {
        ASSERT_EQ(set.size(), 3u);
        EXPECT_EQ(CommandsOf(set[0]), 1u);
        EXPECT_EQ(CommandsOf(set[1]), 1u);
        EXPECT_EQ(CommandsOf(set[2]), 1u);
        EXPECT_TRUE(InCapa(set[0], Capa1At));
        EXPECT_TRUE(InCapa(set[1], Capa2At));
        EXPECT_TRUE(InCapa(set[2], Capa3At));
        EXPECT_FALSE(InCapa(set[1], Capa2Moved));
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    // The model and its variables outlive the host's windows; the list outlives the host.
    GuiModel m_model{"capas"};
    bool m_flag = false;
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

TEST_F(SkinSetTest, ASetTheSkinLacksIsSeason1s)
{
    const auto set = OpenIn("vacia", m_skins);

    ASSERT_TRUE(set.HasValue()) << set.Error();
    ExpectSeason1sSet(set.Value());
    for (const GuiWindowFiles& window : m_host->OpenFiles())
    {
        EXPECT_FALSE(window.fellBack);
    }
    EXPECT_EQ(Warnings(), 0u);
}

TEST_F(SkinSetTest, ASkinThatBringsPartOfASetLeavesTheRestEmpty)
{
    const auto set = OpenIn("parcial", m_skins);

    ASSERT_TRUE(set.HasValue()) << set.Error();
    const std::vector<WindowId>& windows = set.Value();
    ASSERT_EQ(windows.size(), 3u);
    EXPECT_EQ(CommandsOf(windows[0]), 0u);
    EXPECT_EQ(CommandsOf(windows[2]), 0u);
    for (const glm::vec2 pixel : {Capa1At, Capa2At, Capa3At, Capa2Moved})
    {
        EXPECT_FALSE(InCapa(windows[0], pixel));
        EXPECT_FALSE(InCapa(windows[2], pixel));
    }
    EXPECT_EQ(CommandsOf(windows[1]), 1u);
    EXPECT_TRUE(InCapa(windows[1], Capa2Moved));
    EXPECT_FALSE(InCapa(windows[1], Capa2At));
    EXPECT_EQ(Warnings(), 0u);
}

TEST_F(SkinSetTest, ABrokenMemberTakesTheWholeSetToSeason1)
{
    const auto set = OpenIn("rota", m_skins);

    ASSERT_TRUE(set.HasValue()) << set.Error();
    ExpectSeason1sSet(set.Value());
    EXPECT_EQ(WarningsWith("skins/rota/capa-1.rml"), 1u);
    EXPECT_EQ(WarningsWith("season1's capa-1, capa-2 and capa-3 open instead of skin rota's: skins/rota/capa-1.rml"),
              1u);
    EXPECT_EQ(Warnings(), 1u);
    const std::vector<GuiWindowFiles> files = m_host->OpenFiles();
    ASSERT_EQ(files.size(), 3u);
    for (const GuiWindowFiles& window : files)
    {
        EXPECT_TRUE(window.fellBack);
    }
}

TEST_F(SkinSetTest, AMemberThatTakesTheMouseIsRefused)
{
    const auto set = OpenIn("toma", m_skins);

    ASSERT_TRUE(set.HasValue()) << set.Error();
    ExpectSeason1sSet(set.Value());
    EXPECT_EQ(WarningsWith("skins/toma/capa-2.rml"), 1u);
    EXPECT_EQ(WarningsWith("pointer-events"), 1u);
    EXPECT_EQ(Warnings(), 1u);
}

TEST_F(SkinSetTest, APassingSetTakesNoInput)
{
    const auto set = OpenIn("vacia", m_skins);
    ASSERT_TRUE(set.HasValue()) << set.Error();

    EXPECT_TRUE(InCapa(set.Value()[0], Capa1At));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
    EXPECT_FALSE(m_host->Wheel(1.0f));
}

// tarde's capa-2 takes the mouse only once the model sets a class, after the load check passed it; its div is also
// focusable, so a Tab would be taken by a window that takes input.
TEST_F(SkinSetTest, AMemberThatTakesTheMouseLaterNeverTakesAPress)
{
    const auto set = OpenIn("tarde", m_skins);
    ASSERT_TRUE(set.HasValue()) << set.Error();
    EXPECT_EQ(Warnings(), 0u);
    EXPECT_TRUE(InCapa(set.Value()[1], Capa2Moved));

    m_flag = true;
    m_model.Changed("flag");
    m_host->Update();

    EXPECT_FALSE(m_host->MouseMove(Capa2Moved));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
    EXPECT_FALSE(m_host->Wheel(1.0f));
    EXPECT_FALSE(m_host->Key(Input::Key::Tab, true, Input::InputState{}));
    EXPECT_TRUE(InCapa(set.Value()[1], Capa2Moved));
}

// The same skin and toggle in a set that takes input: the class took effect (the press is taken) and the focusable
// div takes the Tab, which is what the test above relies on to mean anything.
TEST_F(SkinSetTest, TardesClassTakesThePressInASetThatTakesInput)
{
    const auto set = OpenIn("tarde", m_skins, GuiInput::Takes);
    ASSERT_TRUE(set.HasValue()) << set.Error();
    EXPECT_FALSE(m_host->MouseMove(Capa2Moved));

    m_flag = true;
    m_model.Changed("flag");
    m_host->Update();

    EXPECT_TRUE(m_host->MouseMove(Capa2Moved));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, false));
    EXPECT_TRUE(m_host->Key(Input::Key::Tab, true, Input::InputState{}));
}

// Only a skin's own member may be empty: season1's must exist, or the set is an error and not a blank window.
TEST_F(SkinSetTest, ASetWhoseSeason1MemberIsMissingIsAnError)
{
    const Tests::TemporaryFolder folder{"skin-set-missing"};
    std::filesystem::copy(std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins", folder.Path() / "skins",
                          std::filesystem::copy_options::recursive);
    std::filesystem::remove(folder.Path() / "skins/season1/capa-2.rml");
    const FolderSkinFiles skins{folder.Path()};

    const auto set = OpenIn("vacia", skins);

    ASSERT_FALSE(set.HasValue());
    EXPECT_NE(set.Error().find("skins/season1/capa-2.rml"), std::string::npos) << set.Error();
}

TEST_F(SkinSetTest, ReopeningAMemberReopensTheSet)
{
    const Tests::TemporaryFolder folder{"skin-set"};
    std::filesystem::copy(std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins", folder.Path() / "skins",
                          std::filesystem::copy_options::recursive);
    const FolderSkinFiles skins{folder.Path()};
    const auto set = OpenIn("rota", skins);
    ASSERT_TRUE(set.HasValue()) << set.Error();
    const std::vector<WindowId> ids = set.Value();
    WriteFile(folder.Path() / "skins/rota/capa-1.rml",
              R"(<rml><head><link type="text/rcss" href="capas.rcss"/></head>)"
              R"(<body data-model="capas"><div style="left: 10dp; top: 70dp;" mu-zone="capa"></div></body></rml>)");

    const auto reopened = m_host->Reopen(ids[2]);
    m_host->Update();

    ASSERT_TRUE(reopened.HasValue()) << reopened.Error();
    EXPECT_TRUE(InCapa(ids[0], {15.0f, 75.0f}));
    EXPECT_FALSE(InCapa(ids[0], Capa1At));
    EXPECT_TRUE(InCapa(ids[1], Capa2Moved));
    EXPECT_FALSE(InCapa(ids[1], Capa2At));
    EXPECT_EQ(CommandsOf(ids[2]), 0u);
    EXPECT_FALSE(InCapa(ids[2], Capa3At));
    std::vector<WindowId> open;
    for (const GuiWindowFiles& window : m_host->OpenFiles())
    {
        open.push_back(window.window);
        EXPECT_FALSE(window.fellBack);
    }
    EXPECT_EQ(std::set<WindowId>(open.begin(), open.end()), std::set<WindowId>(ids.begin(), ids.end()));
}
} // namespace
} // namespace Client::Gui
