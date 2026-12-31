#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsPanel.h"
#include "Gui/SkinFiles.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/ManySizes.h"
#include "gui/support/SkinWindows.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's options panel and its question after a new screen, in the look of the inventory: what they ask of
// the game is what season1's ask, and each control answers where the player sees it.
namespace Client::GameGui
{
namespace
{
constexpr std::array Screens{Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}};
constexpr std::array<std::string_view, 1> OptionsFiles{"opciones"};
constexpr std::array<std::string_view, 1> KeepFiles{"mantener"};
constexpr int Tabs = 5;
constexpr int ListRows = 9;

// Where the panel has its controls, in the Hud canvas's units.
constexpr std::array<glm::vec2, Tabs> TabMiddles{
    {{210.0f, 122.0f}, {265.0f, 122.0f}, {320.0f, 122.0f}, {375.0f, 122.0f}, {430.0f, 122.0f}}};
constexpr glm::vec2 FirstControl{380.0f, 151.0f};
constexpr float RowHeight = 24.0f;
constexpr glm::vec2 SoundsSwitch{446.0f, 175.0f};
// Experimental's switches: the first row's, and the two of the row below.
constexpr glm::vec2 ModernGraphicsSwitch{446.0f, 151.0f};
constexpr glm::vec2 SmoothEdgesSwitch{300.0f, 175.0f};
constexpr glm::vec2 SharpTexturesSwitch{446.0f, 175.0f};
// The fourth of the list's rows, under its field.
constexpr glm::vec2 FourthChoice{380.0f, 212.0f};
constexpr glm::vec2 Aceptar{273.0f, 309.0f};
constexpr glm::vec2 Cancelar{367.0f, 309.0f};
constexpr glm::vec2 Cross{452.5f, 97.5f};
constexpr glm::vec2 Mantener{276.0f, 272.0f};
constexpr glm::vec2 Volver{364.0f, 272.0f};

// From the display mode of the longest name to a window of the same size: the question names the mode before.
ScreenChange OutOfFullscreen()
{
    return {.before = {1920, 1080}, .after = {1920, 1080}, .beforeMode = 2, .afterMode = 0, .saved = {}};
}

// One of the two windows with the example's documents, over a model of its own.
struct ExampleOptions
{
    explicit ExampleOptions(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr)
        : documents(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example))
    {
    }

    // What the document of `name` drew with its model.
    void Open(std::string_view name, Gui::GuiModel& bound)
    {
        ASSERT_NE(documents.host, nullptr);
        const auto opened = documents.host->Open(name, bound);
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
        window = opened.Value();
        Draw();
    }
    void OpenThePanel(const OptionsView& view, const std::optional<OptionsView>& before = std::nullopt)
    {
        target.audioLive = !before.has_value();
        target.graphicsLive = target.audioLive;
        panel.emplace(model, before.value_or(view), view, Tests::ManySizes(), documents.screenOf, target,
                      documents.log);
        Open(OptionsWindow, model);
    }
    void OpenTheQuestion(const ScreenChange& change = ToSixteenByNine())
    {
        keep.emplace(keepModel, change, target, documents.log);
        Open(KeepWindow, keepModel);
    }

    void Draw()
    {
        documents.list.ClearCommands();
        documents.host->Update();
        documents.host->Render(window, Tests::HudOf(documents.screenOf), documents.list);
    }
    // A left click at a point of the canvas, the panel's step and the document drawn again.
    OptionsOutcome Click(glm::vec2 at)
    {
        const Render::CanvasTransform canvas = Tests::HudOf(documents.screenOf);
        static_cast<void>(documents.host->MouseMove({canvas.X(at.x), canvas.Y(at.y)}));
        static_cast<void>(documents.host->MouseButton(Input::MouseButton::Left, true));
        static_cast<void>(documents.host->MouseButton(Input::MouseButton::Left, false));
        OptionsOutcome outcome = panel.has_value() ? panel->Step() : OptionsOutcome{};
        Draw();
        return outcome;
    }

    Tests::SkinDocuments documents;
    CountingTarget target;
    Gui::GuiModel model{std::string(OptionsModelName)};
    Gui::GuiModel keepModel{std::string(KeepScreenModelName)};
    std::optional<OptionsPanel> panel;
    std::optional<KeepScreen> keep;
    Gui::WindowId window{};
};

OptionsView ViewOf(int tab)
{
    OptionsView view = FullHdView();
    view.tab = tab;
    return view;
}

// The statements of `document`'s events in `skin`, in order.
std::vector<std::string> StatementsOf(std::string_view skin, std::string_view document)
{
    static const std::regex Event(R"(data-event-[a-z]+="([^"]*)\")");
    const std::string rml = FileText(InterfaceRoot() / "skins" / skin / std::format("{}.rml", document));
    EXPECT_FALSE(rml.empty());
    std::vector<std::string> statements;
    for (auto match = std::sregex_iterator(rml.begin(), rml.end(), Event); match != std::sregex_iterator(); ++match)
        statements.push_back(match->str());
    std::ranges::sort(statements);
    return statements;
}

TEST(ExampleOptions, TheDocumentsAskTheGameForWhatSeason1sDo)
{
    for (const std::string_view document : {OptionsWindow, KeepWindow})
        EXPECT_EQ(StatementsOf(Example, document), StatementsOf(Gui::Season1Skin, document)) << document;
}

TEST(ExampleOptions, TheWindowsAreDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        ExampleOptions panel(screen);
        ASSERT_NO_FATAL_FAILURE(panel.OpenThePanel(ViewOf(0)));
        for (const glm::vec2 tab : TabMiddles)
            static_cast<void>(panel.Click(tab));
        ExpectTheExamplesOwnFiles(*panel.documents.host, OptionsFiles);
        Tests::ExpectNoWarning(panel.documents.sink);
    }
    ExampleOptions question(Screens.back());
    ASSERT_NO_FATAL_FAILURE(question.OpenTheQuestion());
    ExpectTheExamplesOwnFiles(*question.documents.host, KeepFiles);
    Tests::ExpectNoWarning(question.documents.sink);
}

TEST(ExampleOptions, EachTabAndEachSwitchAnswersWhereItIsDrawn)
{
    ExampleOptions window(Screens.back());
    ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(0)));
    for (int tab = Tabs - 1; tab >= 0; --tab)
    {
        static_cast<void>(window.Click(TabMiddles[static_cast<std::size_t>(tab)]));
        EXPECT_EQ(window.panel->View().tab, tab);
    }
    static_cast<void>(window.Click(TabMiddles[2]));
    const std::vector<Data::Textures::Texture> art = ExampleArt();
    const auto switchArt = [&window, &art]
    {
        const DrawnWindow drawn = ReadTheList(window.documents, Tests::HudOf(window.documents.screenOf), {}, art);
        const DrawnPiece* const piece = ArtOn(
            drawn, {SoundsSwitch.x - 11.0f, SoundsSwitch.y - 6.0f, SoundsSwitch.x + 11.0f, SoundsSwitch.y + 6.0f});
        return piece == nullptr ? 0 : piece->texture->value;
    };
    const auto on = switchArt();
    static_cast<void>(window.Click(SoundsSwitch));
    EXPECT_FALSE(window.panel->View().sounds);
    EXPECT_NE(on, 0);
    EXPECT_NE(switchArt(), 0);
    EXPECT_NE(switchArt(), on);
}

TEST(ExampleOptions, EachExperimentalSwitchTurnsItsOwn)
{
    ExampleOptions window(Screens.back());
    ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(Tabs - 1)));
    static_cast<void>(window.Click(ModernGraphicsSwitch));
    static_cast<void>(window.Click(SharpTexturesSwitch));
    EXPECT_TRUE(window.panel->View().modernGraphics);
    EXPECT_FALSE(window.panel->View().sharpTextures);
    EXPECT_TRUE(window.panel->View().smoothEdges);
    static_cast<void>(window.Click(SmoothEdgesSwitch));
    EXPECT_FALSE(window.panel->View().smoothEdges);
}

TEST(ExampleOptions, AFieldOpensItsListAndARowOfItIsChosen)
{
    ExampleOptions window(Screens.back());
    ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(0)));
    static_cast<void>(window.Click(FirstControl));
    ASSERT_EQ(window.panel->View().dropdown, "resolution");
    EXPECT_EQ(window.panel->View().resolutionsShown, ListRows);
    const int first = window.panel->View().resolutionsFirst;
    static_cast<void>(window.Click(FourthChoice));
    EXPECT_EQ(window.panel->View().dropdown, "");
    EXPECT_EQ(window.panel->View().resolution, first + 3);
    // The other fields of the page open theirs, and a click on the window closes it.
    const std::array<std::pair<float, std::string_view>, 3> fields{
        {{1.0f, "displayMode"}, {3.0f, "vsync"}, {4.0f, "fpsLimit"}}};
    for (const auto& [row, name] : fields)
    {
        static_cast<void>(window.Click(FirstControl + glm::vec2(0.0f, row * RowHeight)));
        EXPECT_EQ(window.panel->View().dropdown, name);
        static_cast<void>(window.Click({185.0f, 320.0f}));
        EXPECT_EQ(window.panel->View().dropdown, "");
    }
}

// The language, in the fourth row of Juego: its list opens under it and has each one in its own words.
TEST(ExampleOptions, ALanguageIsChosenFromItsList)
{
    constexpr glm::vec2 Language{FirstControl.x, FirstControl.y + 3.0f * RowHeight};
    constexpr glm::vec2 SecondChoice{380.0f, 256.0f};
    ExampleOptions window(Screens.back());
    ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(3)));

    static_cast<void>(window.Click(Language));
    ASSERT_EQ(window.panel->View().dropdown, "language");
    static_cast<void>(window.Click(SecondChoice));

    EXPECT_EQ(window.panel->View().dropdown, "");
    EXPECT_EQ(window.panel->View().language, 1);
}

// The slider's bar goes where the click is, from an end of its well to the other.
TEST(ExampleOptions, ASliderGoesToTheClick)
{
    ExampleOptions window(Screens.back());
    ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(2)));
    constexpr float Left = 336.0f;
    constexpr float Track = 78.0f;
    for (const auto& [fraction, volume] :
         std::array<std::pair<float, int>, 3>{{{0.0f, 0}, {1.0f / 3.0f, 3}, {1.0f, 9}}})
    {
        static_cast<void>(window.Click({Left + fraction * Track, FirstControl.y}));
        EXPECT_EQ(window.panel->View().volume, volume);
    }
}

TEST(ExampleOptions, TheButtonsEndIt)
{
    for (const glm::vec2 button : {Aceptar, Cancelar, Cross})
    {
        ExampleOptions window(Screens.back());
        ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(ViewOf(2)));
        static_cast<void>(window.Click(SoundsSwitch));
        const OptionsOutcome outcome = window.Click(button);
        EXPECT_TRUE(outcome.closed);
        EXPECT_EQ(outcome.saved.empty(), button != Aceptar);
    }
    for (const glm::vec2 button : {Mantener, Volver})
    {
        ExampleOptions window(Screens.back());
        ASSERT_NO_FATAL_FAILURE(window.OpenTheQuestion());
        static_cast<void>(window.Click(button));
        const std::vector<Gui::GuiAction> asked = window.keepModel.TakeActions();
        ASSERT_EQ(asked.size(), 1u);
        EXPECT_EQ(asked.front().name, button == Mantener ? "keep" : "revert");
    }
}

// The four pages with both of the panel's lines and the question, with their texts and with ones 40 % longer.
TEST(ExampleOptions, NoTextLeavesItsBoxNorIsOverAnother)
{
    Tests::GuiSkins longer;
    longer.Append("opciones.rcss", std::string(LongerTexts));
    const std::vector<Data::Textures::Texture> art = ExampleArt();
    const auto expectWhole = [&art](ExampleOptions& window)
    {
        const DrawnWindow drawn = ReadTheList(window.documents, Tests::HudOf(window.documents.screenOf), {}, art);
        EXPECT_FALSE(drawn.texts.empty());
        ExpectTextsInTheirBoxes(drawn);
        ExpectTextsApart(drawn);
    };
    const auto expectOn = [&longer, &expectWhole](Core::PixelSize screen)
    {
        for (const Gui::ISkinFiles* const files :
             {static_cast<const Gui::ISkinFiles*>(nullptr), static_cast<const Gui::ISkinFiles*>(&longer)})
        {
            for (int tab = 0; tab < Tabs; ++tab)
            {
                SCOPED_TRACE(std::format("tab {} on {} x {}, {}", tab, screen.width, screen.height,
                                         files == nullptr ? "its texts" : "longer"));
                OptionsView view = ViewOf(tab);
                view.interfaceSize = 150;
                view.displayMode = 2;
                OptionsView before = view;
                before.sounds = false;
                ExampleOptions window(screen, files);
                ASSERT_NO_FATAL_FAILURE(window.OpenThePanel(view, before));
                expectWhole(window);
            }
            for (const ScreenChange& change : {ToSixteenByNine(), OutOfFullscreen()})
            {
                ExampleOptions question(screen, files);
                ASSERT_NO_FATAL_FAILURE(question.OpenTheQuestion(change));
                expectWhole(question);
                Tests::ExpectNoWarning(question.documents.sink);
            }
        }
    };
    for (const Core::PixelSize screen : Screens)
        expectOn(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectOn(Screens.back());
    }
}
} // namespace
} // namespace Client::GameGui
