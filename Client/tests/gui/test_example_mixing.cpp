#include "ChaosMix/ChaosBoxView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/ItemMarks.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>
#include <glm/gtc/epsilon.hpp>
#include <glm/vector_relational.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's chaos box and pet trainer: every zone of season1's is where its drawing is, and no text leaves its
// window or is over another, in any recorded state, at every size of the window and of the interface.
namespace Client::GameGui
{
namespace
{
using ChaosMix::ChaosBoxView;
using Kernel::LayoutBox;
using PetTrainer::TrainerBoxView;
using PetTrainer::TrainerSmallView;

constexpr Core::PixelSize Xga{1024, 768};
constexpr std::array<Core::PixelSize, 4> Screens{{Xga, {1280, 720}, {1920, 1080}, {2560, 1440}}};
constexpr std::array<int, 4> Percents{75, 100, 150, 200};
constexpr std::size_t GridColumns = 8;
constexpr std::size_t GridCells = 32;

constexpr LayoutBox MixWindow{260, 0, 190, 433};
// The trainer's places are the screen's, the chaos box's from its window's corner.
constexpr Kernel::ChaosBoxLayout ChaosLayout{.window = MixWindow, .grid = {15, 56, 160, 80}, .mix = {9, 365, 172, 20}};

Kernel::TrainerLayout TrainerSmallLayout()
{
    Kernel::TrainerLayout layout;
    layout.small = {213, 90, 213, 132};
    layout.menu = {{{226, 150, 187, 26}, {226, 180, 187, 26}, {226, 208, 187, 10}}};
    layout.recovery = {{{226, 150, 187, 26}, {226, 180, 187, 26}}};
    layout.smallClose = {399, 95, 19, 19};
    layout.smallCloseHelp = layout.smallClose;
    return layout;
}

Kernel::TrainerLayout TrainerBoxLayout()
{
    Kernel::TrainerLayout layout;
    layout.box = MixWindow;
    layout.grid = {275, 56, 160, 80};
    layout.mix = {269, 365, 172, 20};
    layout.boxClose = {423, 5, 19, 19};
    return layout;
}

std::string Longer(const std::string& text)
{
    return text.empty() ? text : text + " " + text.substr(0, text.size() * 2 / 5);
}

ChaosBoxView Longer(ChaosBoxView view)
{
    for (std::string* text : {&view.title, &view.tax, &view.name, &view.rate, &view.potionLine, &view.price,
                              &view.jewel, &view.jewelSecond})
        *text = Longer(*text);
    for (ChaosMix::ChaosWarning& warning : view.warnings)
        warning.text = Longer(warning.text);
    return view;
}

TrainerSmallView Longer(TrainerSmallView view)
{
    for (std::string* text : {&view.title, &view.line, &view.name})
        *text = Longer(*text);
    for (PetTrainer::TrainerButtonView& button : view.buttons)
    {
        button.label = Longer(button.label);
        button.price = Longer(button.price);
    }
    return view;
}

TrainerBoxView Longer(TrainerBoxView view)
{
    for (std::string* text :
         {&view.title, &view.tax, &view.name, &view.rate, &view.price, &view.jewel, &view.jewelSecond})
        *text = Longer(*text);
    return view;
}

// Without the helps, which go over what is behind them.
template <typename View> View WithoutHelps(View view)
{
    if constexpr (requires { view.mixHelp; })
        view.mixHelp.shown = false;
    if constexpr (requires { view.closeHelp; })
        view.closeHelp.shown = false;
    return view;
}

// A document of the example on a host of its own.
template <typename Document> class OnScreen
{
public:
    explicit OnScreen(Core::PixelSize screen)
        : m_documents(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example)),
          m_right(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right)),
          m_windows(m_documents.OpenWindows<typename Document::Windows>())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_windows != nullptr;
    }

    // Where the document says the places are, and what it draws, on the Right canvas.
    typename Document::Layout Show(const typename Document::View& view)
    {
        const typename Document::Layout layout = m_windows->Show(view, m_right);
        m_documents.list.ClearCommands();
        m_windows->Draw(m_right, m_documents.list);
        m_drawn = ReadTheList(m_documents, m_right, {}, m_art);
        return layout;
    }

    [[nodiscard]] const DrawnWindow& Drawn() const
    {
        return m_drawn;
    }

    [[nodiscard]] const Tests::SkinDocuments& Documents() const
    {
        return m_documents;
    }

private:
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Tests::SkinDocuments m_documents;
    Render::CanvasTransform m_right;
    std::unique_ptr<typename Document::Windows> m_windows;
    DrawnWindow m_drawn;
};

// The warnings' pieces run on in one paragraph: `drawn` with each run of them as one text.
DrawnWindow WithWholeParagraphs(const DrawnWindow& drawn)
{
    constexpr glm::vec4 WarningColor{1.0f, 154.0f / 255.0f, 134.0f / 255.0f, 1.0f};
    const auto isAWarning = [&WarningColor](const DrawnPiece& text)
    { return glm::all(glm::epsilonEqual(text.color, WarningColor, 0.01f)); };
    DrawnWindow joined;
    bool after = false;
    for (const DrawnPiece& text : drawn.texts)
    {
        const bool warning = isAWarning(text);
        if (warning && after)
        {
            Box& run = joined.texts.back().seen;
            run = {std::min(run.left, text.seen.left), std::min(run.top, text.seen.top),
                   std::max(run.right, text.seen.right), std::max(run.bottom, text.seen.bottom)};
        }
        else
            joined.texts.push_back(text);
        after = warning;
    }
    return joined;
}

class ExampleMixingTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The views of the recorded states with the window open, each with its state's name.
    template <typename Document> std::vector<std::pair<std::string, typename Document::View>> Views()
    {
        std::vector<std::pair<std::string, typename Document::View>> views;
        for (const Tests::PieceState& state : Document::States())
        {
            Tests::ShopScene scene(m_data, Xga);
            if (auto view = Document::ViewOf(scene, state))
                views.emplace_back(state.name, std::move(*view));
        }
        return views;
    }

    // Every text of the document is inside the gold edge of its window, `place`, with some air.
    template <typename Document> void ExpectWholeTextsOf(const LayoutBox& place)
    {
        constexpr float Air = 5.0f;
        const Box edge = GameGui::BoxOf(place);
        const Box window{edge.left + Air, edge.top + Air, edge.right - Air, edge.bottom - Air};
        const auto views = Views<Document>();
        ASSERT_FALSE(views.empty());
        for (const Core::PixelSize screen : Screens)
        {
            for (const int percent : Percents)
            {
                const Tests::ScopedInterfaceScale scale(percent);
                OnScreen<Document> shown(screen);
                ASSERT_TRUE(shown.Opened());
                for (const auto& [name, view] : views)
                {
                    for (const auto& one : {WithoutHelps(view), Longer(WithoutHelps(view))})
                    {
                        SCOPED_TRACE(std::format("{} on {}x{} at {} %", name, screen.width, screen.height, percent));
                        shown.Show(one);
                        for (const DrawnPiece& text : shown.Drawn().texts)
                            EXPECT_TRUE(IsInside(text.seen, window, 0.0f)) << ::testing::PrintToString(text.seen);
                        ExpectTextsApart(WithWholeParagraphs(shown.Drawn()));
                    }
                }
                Tests::ExpectNoWarning(shown.Documents().sink);
            }
        }
    }

    // The 32 cells are the game's, 20 units wide, over the zone that takes the items.
    static void ExpectTheCells(const DrawnWindow& drawn, const LayoutBox& grid)
    {
        for (std::size_t cell = 0; cell < GridCells; ++cell)
        {
            constexpr int CellSize = 20;
            const Box place =
                GameGui::BoxOf({grid.left + CellSize * static_cast<int>(cell % GridColumns),
                                grid.top + CellSize * static_cast<int>(cell / GridColumns), CellSize, CellSize});
            EXPECT_TRUE(std::ranges::any_of(drawn.flats, [&place](const DrawnPiece& piece)
                                            { return AreNear(piece.box, place, HalfAPixel); }))
                << "cell " << cell;
        }
    }

    Tables::GameData m_data;
};

LayoutBox FromTheScreen(LayoutBox box, const LayoutBox& window)
{
    box.left += window.left;
    box.top += window.top;
    return box;
}

// Whether the button's plate is drawn over its zone, and whether it has the light around.
struct ButtonLook
{
    bool drawn = false;
    bool lit = false;

    friend bool operator==(const ButtonLook&, const ButtonLook&) = default;
};

ButtonLook LookOf(const DrawnWindow& drawn, const LayoutBox& zone)
{
    constexpr float Light = 5.0f;
    const Box plate = GameGui::BoxOf(zone);
    const Box light{plate.left - Light, plate.top - Light, plate.right + Light, plate.bottom + Light};
    const auto isThere = [&drawn](const Box& box)
    {
        return std::ranges::any_of(drawn.art,
                                   [&box](const DrawnPiece& piece) { return AreNear(piece.box, box, HalfAPixel); });
    };
    return {.drawn = isThere(plate), .lit = isThere(light)};
}

TEST_F(ExampleMixingTest, EachDocumentIsTheExamples)
{
    constexpr std::array<std::string_view, 1> Chaos{"caos"};
    constexpr std::array<std::string_view, 2> Trainer{"entrenador", "entrenador-caja"};
    {
        const OnScreen<Tests::ChaosBoxDocument> chaos(Xga);
        ASSERT_TRUE(chaos.Opened());
        ExpectTheExamplesOwnFiles(*chaos.Documents().host, Chaos);
    }
    const OnScreen<Tests::TrainerBoxDocument> trainer(Xga);
    ASSERT_TRUE(trainer.Opened());
    ExpectTheExamplesOwnFiles(*trainer.Documents().host, Trainer);
}

TEST_F(ExampleMixingTest, TheChaosBoxsZonesAreWhereTheirDrawingsAre)
{
    for (const Core::PixelSize screen : Screens)
    {
        OnScreen<Tests::ChaosBoxDocument> shown(screen);
        ASSERT_TRUE(shown.Opened());
        for (const auto& [name, view] : Views<Tests::ChaosBoxDocument>())
        {
            SCOPED_TRACE(std::format("{} at {}", name, screen.width));
            EXPECT_EQ(shown.Show(view), ChaosLayout);
            ExpectTheCells(shown.Drawn(), FromTheScreen(ChaosLayout.grid, MixWindow));
            EXPECT_EQ(LookOf(shown.Drawn(), FromTheScreen(ChaosLayout.mix, MixWindow)),
                      (ButtonLook{.drawn = !view.requested, .lit = !view.requested && view.named}));
        }
    }
}

TEST_F(ExampleMixingTest, TheTrainersBoxsZonesAreWhereTheirDrawingsAre)
{
    const Kernel::TrainerLayout places = TrainerBoxLayout();
    for (const Core::PixelSize screen : Screens)
    {
        OnScreen<Tests::TrainerBoxDocument> shown(screen);
        ASSERT_TRUE(shown.Opened());
        for (const auto& [name, view] : Views<Tests::TrainerBoxDocument>())
        {
            SCOPED_TRACE(std::format("{} at {}", name, screen.width));
            EXPECT_EQ(shown.Show(view), places);
            ExpectTheCells(shown.Drawn(), places.grid);
            EXPECT_EQ(LookOf(shown.Drawn(), places.mix), (ButtonLook{.drawn = true, .lit = view.named}));
            EXPECT_NE(ArtOn(shown.Drawn(), GameGui::BoxOf(places.boxClose)), nullptr);
        }
    }
}

// The menu's third place is not drawn, as in season1.
TEST_F(ExampleMixingTest, TheTrainersMenusZonesAreWhereTheirDrawingsAre)
{
    const Kernel::TrainerLayout places = TrainerSmallLayout();
    for (const Core::PixelSize screen : Screens)
    {
        OnScreen<Tests::TrainerMenuDocument> shown(screen);
        ASSERT_TRUE(shown.Opened());
        for (const auto& [name, view] : Views<Tests::TrainerMenuDocument>())
        {
            SCOPED_TRACE(std::format("{} at {}", name, screen.width));
            EXPECT_EQ(shown.Show(view), places);
            for (const LayoutBox& button : places.recovery)
                EXPECT_TRUE(LookOf(shown.Drawn(), button).drawn) << ::testing::PrintToString(GameGui::BoxOf(button));
            EXPECT_FALSE(LookOf(shown.Drawn(), places.menu[2]).drawn);
            EXPECT_NE(ArtOn(shown.Drawn(), GameGui::BoxOf(places.smallClose)), nullptr);
        }
    }
}

// The colors of what is flat over the first cell of `grid`.
std::vector<glm::vec4> FirstCellColors(const DrawnWindow& drawn, const LayoutBox& grid)
{
    const Box cell = GameGui::BoxOf({grid.left, grid.top, 20, 20});
    std::vector<glm::vec4> colors;
    for (const DrawnPiece& piece : drawn.flats)
    {
        if (AreNear(piece.box, cell, HalfAPixel))
            colors.push_back(piece.color);
    }
    return colors;
}

// A cell says where the held item fits, where it does not and that a jewel goes there; each apart from an item's.
template <typename Document> void ExpectTheCellsMarks(typename Document::View view, const LayoutBox& grid)
{
    constexpr std::array<Ui::ItemMark, 4> Marks{Ui::ItemMark::Normal, Ui::ItemMark::Over, Ui::ItemMark::Refused,
                                                Ui::ItemMark::Jewel};
    OnScreen<Document> shown(Xga);
    ASSERT_TRUE(shown.Opened());
    ASSERT_EQ(view.cells.size(), GridCells);
    std::vector<std::vector<glm::vec4>> looks;
    for (const Ui::ItemMark mark : Marks)
    {
        view.cells.front() = {.filled = true, .mark = mark};
        shown.Show(view);
        looks.push_back(FirstCellColors(shown.Drawn(), grid));
        ASSERT_FALSE(looks.back().empty());
    }
    view.cells.front() = {};
    shown.Show(view);
    looks.push_back(FirstCellColors(shown.Drawn(), grid));
    for (std::size_t one = 0; one < looks.size(); ++one)
    {
        for (std::size_t other = one + 1; other < looks.size(); ++other)
            EXPECT_NE(looks[one], looks[other]) << one << " and " << other;
    }
}

TEST_F(ExampleMixingTest, EachMarkOfACellHasItsColor)
{
    ExpectTheCellsMarks<Tests::ChaosBoxDocument>(Views<Tests::ChaosBoxDocument>().front().second,
                                                 FromTheScreen(ChaosLayout.grid, MixWindow));
    ExpectTheCellsMarks<Tests::TrainerBoxDocument>(Views<Tests::TrainerBoxDocument>().front().second,
                                                   TrainerBoxLayout().grid);
}

// The plate of one of these buttons, and the colors and the heights of its words.
struct RowLook
{
    std::vector<std::uint16_t> art;
    std::vector<glm::vec4> words;
    std::vector<float> tops;
};

RowLook RowLookOf(const DrawnWindow& drawn, const LayoutBox& zone)
{
    RowLook look;
    const Box box = GameGui::BoxOf(zone);
    for (const DrawnPiece& art : drawn.art)
    {
        if (IsCentredOn(art.box, box) && art.texture.has_value())
            look.art.push_back(art.texture->value);
    }
    for (const DrawnPiece& text : TextsIn(drawn, box))
    {
        look.words.push_back(text.color);
        look.tops.push_back(text.box.top);
    }
    return look;
}

// A row without its pet is off, and a price that the zen does not reach is red.
TEST_F(ExampleMixingTest, TheTrainersRowsSayWhatIsMissing)
{
    OnScreen<Tests::TrainerMenuDocument> shown(Xga);
    ASSERT_TRUE(shown.Opened());
    PetTrainer::TrainerSmallView view;
    view.recovery = true;
    view.buttons.fill({.label = "Caballo", .price = "1,000 Zen"});
    const Kernel::TrainerLayout places = TrainerSmallLayout();
    for (std::size_t row = 0; row < view.buttons.size(); ++row)
    {
        SCOPED_TRACE(row);
        const auto lookAs = [&](PetTrainer::TrainerLabel label, PetTrainer::TrainerPrice price)
        {
            PetTrainer::TrainerSmallView one = view;
            one.buttons.at(row).look = label;
            one.buttons.at(row).priceLook = price;
            shown.Show(one);
            return RowLookOf(shown.Drawn(), places.recovery.at(row));
        };
        const RowLook there = lookAs(PetTrainer::TrainerLabel::Normal, PetTrainer::TrainerPrice::Normal);
        const RowLook noPet = lookAs(PetTrainer::TrainerLabel::NoPet, PetTrainer::TrainerPrice::Normal);
        const RowLook tooDear = lookAs(PetTrainer::TrainerLabel::Normal, PetTrainer::TrainerPrice::Short);
        const RowLook noPrice = lookAs(PetTrainer::TrainerLabel::Normal, PetTrainer::TrainerPrice::NoPet);
        ASSERT_EQ(there.words.size(), 2u);
        ASSERT_EQ(noPet.words.size(), 2u);
        ASSERT_EQ(tooDear.words.size(), 2u);
        ASSERT_EQ(noPrice.words.size(), 2u);
        EXPECT_NE(noPet.art, there.art);
        EXPECT_NE(noPet.words.front(), there.words.front());
        EXPECT_NE(tooDear.words.back(), there.words.back());
        EXPECT_NE(noPrice.words.back(), there.words.back());
    }
}

// The mix button that is off neither lights nor sinks while the mouse button is down on it; one that is on does.
template <typename Document> void ExpectAnOffMixNotToBePressed(typename Document::View view, const LayoutBox& zone)
{
    // Large, so that the half unit the word sinks is a pixel.
    OnScreen<Document> shown(Screens.back());
    ASSERT_TRUE(shown.Opened());
    view.mixHelp.shown = false;
    for (const bool named : {false, true})
    {
        SCOPED_TRACE(named);
        view.named = named;
        view.mixPressed = false;
        shown.Show(view);
        const RowLook still = RowLookOf(shown.Drawn(), zone);
        view.mixPressed = true;
        shown.Show(view);
        const RowLook pressed = RowLookOf(shown.Drawn(), zone);
        ASSERT_EQ(still.words.size(), 1u);
        ASSERT_EQ(pressed.words.size(), 1u);
        EXPECT_EQ(pressed.art != still.art, named);
        EXPECT_EQ(pressed.words != still.words, named);
        EXPECT_EQ(pressed.tops != still.tops, named);
    }
}

TEST_F(ExampleMixingTest, AnOffMixButtonIsNotPressed)
{
    ChaosBoxView chaos = Views<Tests::ChaosBoxDocument>().front().second;
    chaos.requested = false;
    ExpectAnOffMixNotToBePressed<Tests::ChaosBoxDocument>(chaos, FromTheScreen(ChaosLayout.mix, MixWindow));
    ExpectAnOffMixNotToBePressed<Tests::TrainerBoxDocument>(Views<Tests::TrainerBoxDocument>().front().second,
                                                            TrainerBoxLayout().mix);
}

TEST_F(ExampleMixingTest, TheChaosBoxsTextsAreWhole)
{
    ExpectWholeTextsOf<Tests::ChaosBoxDocument>(MixWindow);
}

TEST_F(ExampleMixingTest, TheTrainersTextsAreWhole)
{
    ExpectWholeTextsOf<Tests::TrainerBoxDocument>(MixWindow);
    ExpectWholeTextsOf<Tests::TrainerMenuDocument>(TrainerSmallLayout().small);
}

// The buttons say what they do: the game's help over them adds nothing, and the skin leaves it out.
template <typename Document, typename View> void ExpectNoHelpOverTheMix(View view)
{
    OnScreen<Document> shown(Xga);
    ASSERT_TRUE(shown.Opened());
    view.mixHelp.shown = false;
    shown.Show(view);
    const std::size_t texts = shown.Drawn().texts.size();
    const std::size_t art = shown.Drawn().art.size();
    view.mixHelp = {.shown = true, .text = "Combinar"};
    shown.Show(view);
    EXPECT_EQ(shown.Drawn().texts.size(), texts);
    EXPECT_EQ(shown.Drawn().art.size(), art);
}

TEST_F(ExampleMixingTest, TheMixButtonsHaveNoHelpOverThem)
{
    ExpectNoHelpOverTheMix<Tests::ChaosBoxDocument>(Views<Tests::ChaosBoxDocument>().front().second);
    ExpectNoHelpOverTheMix<Tests::TrainerBoxDocument>(Views<Tests::TrainerBoxDocument>().front().second);
}

// The worst of the box: everything that it can say at once, and longer.
TEST_F(ExampleMixingTest, TheBoxHasRoomForAllItSays)
{
    ChaosBoxView view;
    view.title = "Combinacion Regular";
    view.tax = "Valor da taxa: 0% (atualizado em tempo real)";
    view.taxed = true;
    view.named = true;
    view.name = "Combinar un item +10 con una Jewel of Chaos";
    view.rate = "Combinando chance de sucesso : 100%";
    view.potionLine = "Posibilidad extra del amuleto de la suerte: +25%";
    view.price = "Combinando Zen necesario: 2,000,000,000";
    view.jewel = "Usted tiene que tener la Jewel of Chaos en el Combinando";
    view.jewelSecond = "para combinar los elementos. ";
    view.warnings = {
        {0, "ATENCION: En caso "}, {1, "de errores los items pueden "}, {2, "o desaparecer o bajar el nivel. "}};
    constexpr Box OverTheButton{269.0f, 146.0f, 441.0f, 360.0f};
    OnScreen<Tests::ChaosBoxDocument> shown(Xga);
    ASSERT_TRUE(shown.Opened());
    for (const ChaosBoxView& one : {view, Longer(view)})
    {
        shown.Show(one);
        ExpectTextsApart(WithWholeParagraphs(shown.Drawn()));
        // The title, the tax, the button's word and the price are out of it.
        EXPECT_EQ(TextsIn(shown.Drawn(), OverTheButton).size(), shown.Drawn().texts.size() - 4);
        for (const DrawnPiece& text : TextsIn(shown.Drawn(), OverTheButton))
            EXPECT_TRUE(IsInside(text.seen, OverTheButton, 0.0f)) << ::testing::PrintToString(text.seen);
    }
}
} // namespace
} // namespace Client::GameGui
