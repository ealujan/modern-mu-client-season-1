#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/LetterCount.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;

constexpr int Letter = 6;

// Writes down each text it rasterizes: what a mu-text shows, once for each text it shows.
class RecordingFont final : public Render::Text::IGlyphRasterizer
{
public:
    RecordingFont(const Render::ScreenLayout& layout, std::vector<std::string>& texts)
        : m_layout(layout), m_texts(texts)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind font, std::string_view text) const override
    {
        return {Tests::LetterCount(text) * Letter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask /*ink*/) const override
    {
        m_texts.emplace_back(text);
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<std::string>& m_texts;
};

// The test skin propia, whose lang/es.po lacks a word that season1's has. palabras.rml, season1's, shows words in
// mu-text; palabra.rml, propia's, one in a text of its own letters.
class GuiWordsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        m_model.Bind("modo", &m_modo);
        m_model.Bind("segundos", &m_segundos);
        m_model.Bind("dicho", &m_dicho);
        UseSkins(m_skins);
    }

    void UseSkins(const ISkinFiles& skins)
    {
        m_host.reset();
        const auto fonts = [this](const Render::ScreenLayout& layout)
            -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
        { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<RecordingFont>(layout, m_texts)); };
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = skins,
                                                .skin = "propia",
                                                .fonts = fonts},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
    }

    WindowId Open(std::string_view name)
    {
        const auto window = m_host->Open(name, m_model);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        return window.HasValue() ? window.Value() : WindowId{};
    }

    // The texts of its mu-text that were not drawn before.
    std::vector<std::string> NewTextsOf(WindowId window)
    {
        m_texts.clear();
        Draw(window);
        return std::exchange(m_texts, {});
    }

    // Where each corner of what the window draws is.
    std::vector<glm::vec2> CornersOf(WindowId window)
    {
        Draw(window);
        std::vector<glm::vec2> corners;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
            {
                corners.push_back(vertex.position + command.translation);
            }
        }
        return corners;
    }

    void Draw(WindowId window)
    {
        m_host->Update();
        m_list.ClearCommands();
        m_host->Render(window, Render::ScreenLayout::For(Render::ReferenceScreen).Transform(Render::Canvas::Center),
                       m_list);
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    std::vector<std::string> m_texts;
    // The model and its variables outlive the host's windows; the list outlives the host.
    std::string m_modo = "Window";
    int m_segundos = 9;
    std::string m_dicho = "Options";
    GuiModel m_model{"palabras"};
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

TEST_F(GuiWordsTest, WithoutALanguageTheWordsShowAsWritten)
{
    const WindowId window = Open("palabras");

    // The last mu-text's "Options" is the first one's, already rasterized.
    EXPECT_EQ(NewTextsOf(window),
              (std::vector<std::string>{"Options", "Back to Window in 9 s.", "Nowhere", "Don't show", "Close"}));
}

// "Nowhere" is in no catalog; "Close" only in season1's; and the game's own text, "Options", is no word.
TEST_F(GuiWordsTest, ALanguageTranslatesTheWordsOfTheOpenWindows)
{
    const WindowId window = Open("palabras");
    static_cast<void>(NewTextsOf(window));

    m_host->SetLanguage("es");

    EXPECT_EQ(NewTextsOf(window),
              (std::vector<std::string>{"Opciones", "Vuelve a Window en 9 s.", "No mostrar", "Cerrar"}));
}

TEST_F(GuiWordsTest, AWindowOpenedAfterwardsIsInTheLanguage)
{
    m_host->SetLanguage("es");

    const WindowId window = Open("palabras");

    EXPECT_EQ(NewTextsOf(window), (std::vector<std::string>{"Opciones", "Vuelve a Window en 9 s.", "Nowhere",
                                                            "No mostrar", "Cerrar", "Options"}));
}

TEST_F(GuiWordsTest, ASentenceFollowsItsArguments)
{
    m_host->SetLanguage("es");
    const WindowId window = Open("palabras");
    static_cast<void>(NewTextsOf(window));

    m_segundos = 8;
    m_model.Changed("segundos");

    EXPECT_EQ(NewTextsOf(window), std::vector<std::string>{"Vuelve a Window en 8 s."});
}

TEST_F(GuiWordsTest, ATextOfTheDocumentsOwnLettersIsTranslated)
{
    const WindowId word = Open("palabra");
    const std::vector<glm::vec2> english = CornersOf(Open("palabra-inglesa"));
    const std::vector<glm::vec2> spanish = CornersOf(Open("palabra-castellana"));
    ASSERT_FALSE(english.empty());
    ASSERT_NE(english, spanish);
    EXPECT_EQ(CornersOf(word), english);

    m_host->SetLanguage("es");

    EXPECT_EQ(CornersOf(word), spanish);
}

TEST_F(GuiWordsTest, EnglishAndALanguageWithoutACatalogGiveTheWordsAsWritten)
{
    const WindowId window = Open("palabra");
    const std::vector<glm::vec2> written = CornersOf(window);
    for (const std::string_view language : {"en", "fr"})
    {
        m_host->SetLanguage("es");
        ASSERT_NE(CornersOf(window), written);

        m_host->SetLanguage(language);

        EXPECT_EQ(CornersOf(window), written) << language;
    }
}

TEST_F(GuiWordsTest, TheWindowsOfASetAreTranslatedTogether)
{
    constexpr std::array<std::string_view, 2> Names{"palabra", "palabra-castellana"};
    const auto set = m_host->OpenSet(Names, m_model, GuiInput::Takes);
    ASSERT_TRUE(set.HasValue()) << set.Error();
    ASSERT_NE(CornersOf(set.Value()[0]), CornersOf(set.Value()[1]));

    m_host->SetLanguage("es");

    EXPECT_EQ(CornersOf(set.Value()[0]), CornersOf(set.Value()[1]));
}

TEST_F(GuiWordsTest, AWindowThatDoesNotLoadStaysAsItWasWithAWarning)
{
    Tests::TemporaryFolder folder{"words"};
    const FolderSkinFiles files{folder.Path()};
    const std::filesystem::path skin = folder.Path() / "skins" / "propia";
    std::filesystem::create_directories(skin);
    std::filesystem::copy(std::filesystem::path(MU_CLIENT_GUI_DATA_DIR) / "skins/propia", skin,
                          std::filesystem::copy_options::recursive);
    UseSkins(files);
    const WindowId window = Open("palabra");
    const std::vector<glm::vec2> before = CornersOf(window);
    std::ofstream(skin / "palabra.rml", std::ios::binary)
        << "<rml><body data-model=\"palabras\"><p></div></body></rml>";

    m_host->SetLanguage("es");

    EXPECT_EQ(CornersOf(window), before);
    EXPECT_TRUE(std::ranges::any_of(m_sink.lines, [](const std::string& line)
                                    { return line.find("stays as it was") != std::string::npos; }));
}
} // namespace
} // namespace Client::Gui
