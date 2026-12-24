#include "Gui/SkinFiles.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PathText.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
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
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <format>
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

// RmlUi keeps one template for each name, so two skins' (or two files') `<template name="x">` clash: the later one
// silently takes the name. Every name is defined by one file under `skins`; the names defined twice, with their files.
std::map<std::string, std::vector<std::string>> TemplateDefinitionsIn(const std::filesystem::path& skins)
{
    static const std::regex Definition(R"re(<template\s+name="([^"]+)")re");
    std::map<std::string, std::vector<std::string>> defined;
    for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(skins))
    {
        if (!entry.is_regular_file() || entry.path().extension() != ".rml")
            continue;
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        for (std::sregex_iterator found(text.begin(), text.end(), Definition), end; found != end; ++found)
            defined[(*found)[1].str()].push_back(std::filesystem::relative(entry.path(), skins).generic_string());
    }
    return defined;
}

std::map<std::string, std::vector<std::string>> DuplicateTemplateNames(const std::filesystem::path& skins)
{
    std::map<std::string, std::vector<std::string>> duplicates;
    for (auto& [name, files] : TemplateDefinitionsIn(skins))
    {
        if (files.size() > 1)
            duplicates.emplace(name, std::move(files));
    }
    return duplicates;
}

// The skins the client ships: season1's templates (`s1-boton`, `s1-caja`, `s1-barra-lista`) have a name of their own.
TEST(SkinTemplatesTest, TheShippedSkinsDefineEachTemplateOnce)
{
    const std::filesystem::path skins = Tests::RepoDataDir().parent_path() / "Interface" / "skins";
    EXPECT_TRUE(DuplicateTemplateNames(skins).empty());
    const auto defined = TemplateDefinitionsIn(skins);
    for (const char* name : {"s1-boton", "s1-caja", "s1-barra-lista"})
        EXPECT_EQ(defined.contains(name) ? defined.at(name).size() : 0U, 1U) << name;
}

// A skin that defines `s1-boton` again (in its own folder) is the clash the check reports.
TEST(SkinTemplatesTest, ADuplicateTemplateNameFails)
{
    Tests::TemporaryFolder root{"skin-templates"};
    constexpr std::string_view Template = "<template name=\"s1-boton\" content=\"content\"><body><div id=\"content\"/>"
                                          "</body></template>";
    WriteFile(root.Path() / "season1" / "boton-viejo.rml", Template);
    WriteFile(root.Path() / "season1" / "gremio.rml", "<rml><body/></rml>");
    EXPECT_TRUE(DuplicateTemplateNames(root.Path()).empty());

    WriteFile(root.Path() / "otra" / "boton.rml", Template);

    const auto duplicates = DuplicateTemplateNames(root.Path());
    ASSERT_EQ(duplicates.size(), 1U);
    EXPECT_EQ(duplicates.begin()->first, "s1-boton");
    EXPECT_EQ(duplicates.begin()->second.size(), 2U);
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

TEST_F(FolderSkinFilesTest, AFileWithALetterOutsideAsciiIsFound)
{
    const std::string name = "skins/season1/m\xC3\xBC.rml";
    WriteFile(m_root.Path() / Core::PathFromUtf8(name).value(), "<rml/>");

    EXPECT_EQ(m_files.Read(name), std::optional<std::string>("<rml/>"));
}

TEST_F(FolderSkinFilesTest, ANameThatIsNotUtf8ReadsNothing)
{
    EXPECT_EQ(m_files.Read("skins/season1/m\xFF.rml"), std::nullopt);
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
    EXPECT_EQ(paths, (std::vector<std::string>{"skins/ajena/capa-uno.rml",
                                               "skins/ajena/prueba.rml",
                                               "skins/ajena/zonas.rml",
                                               "skins/rota/prueba.rml",
                                               "skins/season1/boton.rml",
                                               "skins/season1/campo-area.rml",
                                               "skins/season1/campo.rml",
                                               "skins/season1/capa-dos.rml",
                                               "skins/season1/capa-uno.rml",
                                               "skins/season1/escribe.rml",
                                               "skins/season1/exacto.rml",
                                               "skins/season1/lista.rml",
                                               "skins/season1/marcas-exactas.rml",
                                               "skins/season1/marcas-padre.rml",
                                               "skins/season1/marcas.rml",
                                               "skins/season1/pixeles.rml",
                                               "skins/season1/prueba.rml",
                                               "skins/season1/registros-anidados.rml",
                                               "skins/season1/registros.rml",
                                               "skins/season1/textos-modos.rml",
                                               "skins/season1/textos-pixeles.rml",
                                               "skins/season1/textos.rml",
                                               "skins/season1/zonas-indices.rml",
                                               "skins/season1/zonas-lista.rml",
                                               "skins/season1/zonas.rml"}));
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

// The test skins of the login (front end Task 4): movida brings the account window with its OK moved 40 pixels, and
// rota-entrada the same one with a closing tag that does not match. A skin brings only the windows it has; the other
// login windows are season1's. They are folders of data/skins, which test_skin_files does not embed (the scenes' tests
// read them).
TEST_F(SkinFallbackTest, TheLoginTestSkinsBringOnlyTheAccountWindow)
{
    for (const std::string_view skin : {"movida", "rota-entrada"})
    {
        SCOPED_TRACE(skin);
        EXPECT_TRUE(m_skins.HasFolder(std::format("skins/{}", skin)));
        EXPECT_EQ(DocumentPath(m_skins, skin, "entrada"), std::format("skins/{}/entrada.rml", skin));
        for (const std::string_view other :
             {"servidores", "barra-entrada", "creditos", "menu", "aviso", "entrada-textos"})
            EXPECT_EQ(DocumentPath(m_skins, skin, other), std::format("skins/season1/{}.rml", other)) << other;
    }
    // movida's document is a whole one: it carries the window and the move, rota-entrada's is cut.
    const std::optional<std::string> moved = m_skins.Read("skins/movida/entrada.rml");
    ASSERT_TRUE(moved.has_value());
    EXPECT_NE(moved->find("login-window"), std::string::npos);
    const std::optional<std::string> broken = m_skins.Read("skins/rota-entrada/entrada.rml");
    ASSERT_TRUE(broken.has_value());
    EXPECT_NE(broken->find("</span>"), std::string::npos);
}

// movida also brings the create window (front end Task 6): the whole window, its art and its preview's 3D, 30 area
// pixels to the right. The selection's other documents (and its Esc window and notice, the login's) are season1's.
TEST_F(SkinFallbackTest, TheSelectionTestSkinBringsOnlyTheCreateWindow)
{
    EXPECT_EQ(DocumentPath(m_skins, "movida", "crear"), "skins/movida/crear.rml");
    for (const std::string_view other : {"seleccion", "crear-fondo", "globos-seleccion", "menu", "aviso"})
        EXPECT_EQ(DocumentPath(m_skins, "movida", other), std::format("skins/season1/{}.rml", other)) << other;
    const std::optional<std::string> moved = m_skins.Read("skins/movida/crear.rml");
    ASSERT_TRUE(moved.has_value());
    EXPECT_NE(moved->find("create-preview"), std::string::npos);
    EXPECT_NE(moved->find("(left + 30)"), std::string::npos);
}

// season1's loading documents (front end Task 8) are its own files in the repository's skins, with the sheet they
// share; a skin that brings neither (the test skin movida) draws season1's, like the login's.
TEST_F(SkinFallbackTest, Season1HasTheLoadingDocumentsAndASkinWithoutThemUsesThem)
{
    const FolderSkinFiles repository{Tests::RepoDataDir().parent_path() / "Interface"};
    for (const std::string_view document : {"cargando", "cargando-mundo"})
    {
        SCOPED_TRACE(document);
        EXPECT_EQ(DocumentPath(repository, "season1", document), std::format("skins/season1/{}.rml", document));
        EXPECT_EQ(DocumentPath(repository, "movida", document), std::format("skins/season1/{}.rml", document));
        EXPECT_TRUE(repository.Read(std::format("skins/season1/{}.rml", document)).has_value());
    }
    EXPECT_TRUE(repository.Read("skins/season1/cargando.rcss").has_value());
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
} // namespace
} // namespace Client::Gui
