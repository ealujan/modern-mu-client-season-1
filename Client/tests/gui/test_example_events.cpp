#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "Gui/EventWindows.h"
#include "Gui/GuiHost.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/EventScenes.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// The example skin's event windows: Devil Square's, Blood Castle's and the Golden Archer's. Every recorded state in the
// skin's own art and letters, each control where the zone that takes its click is, the row of the hero's level apart
// from the others, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Events::EventChipView;
using Events::EventNpcView;
using Events::EventWindowLayer;
using Kernel::LayoutBox;

struct EventPlaces
{
    LayoutBox window;
    // The zones with an index: the rows, or where the chips' two items stand.
    std::vector<LayoutBox> numbered;
    std::optional<LayoutBox> button;
    std::optional<LayoutBox> confirm;
    std::optional<LayoutBox> close;
};

// One event window as the tests of the windows with items see theirs (ExampleShop).
template <EventWindowLayer Layer> class EventWindow
{
public:
    static constexpr bool IsChips = Layer == EventWindowLayer::Chips;
    using View = std::conditional_t<IsChips, EventChipView, EventNpcView>;

    [[nodiscard]] static Core::Expected<std::unique_ptr<EventWindow>, std::string> Open(Gui::GuiHost& host)
    {
        auto window = std::make_unique<EventWindow>();
        auto opened = EventWindows::Open(host, window->m_log);
        if (!opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        window->m_windows = std::move(opened).Value();
        return window;
    }

    [[nodiscard]] EventPlaces Show(const View& view, const Render::CanvasTransform& canvas)
    {
        if constexpr (IsChips)
            m_windows->Show(Layer, {.chips = &view}, canvas);
        else
            m_windows->Show(Layer, {.npc = &view}, canvas);
        EventPlaces places;
        const std::optional<LayoutBox> window = Zone("ventana", -1);
        EXPECT_TRUE(window.has_value());
        places.window = window.value_or(LayoutBox{});
        const auto fromTheCorner = [&](std::string_view name, int index)
        {
            std::optional<LayoutBox> zone = Zone(name, index);
            if (zone.has_value())
            {
                zone->left -= places.window.left;
                zone->top -= places.window.top;
            }
            return zone;
        };
        for (int index = 0; const auto zone = fromTheCorner(Numbered, index); ++index)
            places.numbered.push_back(*zone);
        places.button = fromTheCorner("boton", -1);
        places.confirm = fromTheCorner("confirmar", -1);
        places.close = fromTheCorner("cerrar", -1);
        return places;
    }

    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        m_windows->Draw(Layer, canvas, list);
    }

private:
    static constexpr std::string_view Numbered = Layer == EventWindowLayer::DevilSquare   ? "cuadro"
                                                 : Layer == EventWindowLayer::BloodCastle ? "puente"
                                                                                          : "objeto";

    [[nodiscard]] std::optional<LayoutBox> Zone(std::string_view name, int index) const
    {
        const std::optional<Ui::Rect> zone = m_windows->Zone(Layer, name, index);
        if (!zone.has_value() || zone->width == 0)
            return std::nullopt;
        return LayoutBox{zone->x, zone->y, zone->width, zone->height};
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    std::unique_ptr<EventWindows> m_windows;
};

template <EventWindowLayer Layer> struct EventDocument
{
    using Windows = EventWindow<Layer>;
    using View = typename Windows::View;
    using Layout = EventPlaces;
};

using SquareDocument = EventDocument<EventWindowLayer::DevilSquare>;
using CastleDocument = EventDocument<EventWindowLayer::BloodCastle>;
using ChipDocument = EventDocument<EventWindowLayer::Chips>;

// The recorded states of the layer's window, by their name.
template <typename Document> std::vector<std::pair<std::string, typename Document::View>> StatesOf()
{
    std::vector<std::pair<std::string, typename Document::View>> views;
    if constexpr (std::is_same_v<Document, ChipDocument>)
    {
        for (Tests::EventChipShown& shown : Tests::ShownChipViews(FullHd))
            views.emplace_back(std::move(shown.state), std::move(shown.view));
    }
    else
    {
        constexpr bool IsSquare = std::is_same_v<Document, SquareDocument>;
        for (Tests::EventNpcShown& shown : Tests::ShownNpcViews(FullHd))
        {
            if ((shown.layer == EventWindowLayer::DevilSquare) == IsSquare)
                views.emplace_back(std::move(shown.state), std::move(shown.view));
        }
    }
    return views;
}

template <typename Document> typename Document::View StateOf(std::string_view name)
{
    for (auto& [state, view] : StatesOf<Document>())
    {
        if (state == name)
            return view;
    }
    ADD_FAILURE() << "no state " << name;
    return {};
}

// Where the hero's level enters.
std::vector<std::size_t> OpenRowsOf(const EventNpcView& view)
{
    std::vector<std::size_t> open;
    for (std::size_t row = 0; row < view.rows.size(); ++row)
    {
        if (view.rows[row].open)
            open.push_back(row);
    }
    return open;
}

template <typename Document> class ExampleEventEntryTest : public ExampleShopTest<Document>
{
};

using EntryDocuments = ::testing::Types<SquareDocument, CastleDocument>;
TYPED_TEST_SUITE(ExampleEventEntryTest, EntryDocuments);

TYPED_TEST(ExampleEventEntryTest, EveryStateIsDrawnWithEachRowOverItsZone)
{
    const auto states = StatesOf<TypeParam>();
    ASSERT_FALSE(states.empty());
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        ExampleShop<TypeParam> window(screen);
        ASSERT_TRUE(window.Opened());
        for (const auto& [name, view] : states)
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = window.Draw(view);
            const EventPlaces& places = window.Layout();
            EXPECT_EQ(places.window, (LayoutBox{260, 0, 190, 433}));
            ASSERT_EQ(places.numbered.size(), view.rows.size());
            std::vector<Box> rows;
            for (const LayoutBox& row : places.numbered)
            {
                rows.push_back(BoxOf(row));
                EXPECT_EQ(TextsIn(drawn, rows.back()).size(), 1u);
                EXPECT_NE(ArtOn(drawn, rows.back()), nullptr);
                // The inventory's buttons are 20 high.
                EXPECT_GE(row.height, 20);
            }
            ExpectApartInside(rows, BesideWindow);
        }
        window.ExpectTheExamplesOwnFiles(std::is_same_v<TypeParam, SquareDocument> ? "plaza-del-diablo"
                                                                                   : "castillo-de-sangre");
    }
}

// The game's texts, and the same 40 % longer: the story stays over the rows, and each row's text in its row.
TYPED_TEST(ExampleEventEntryTest, EveryTextIsWholeAndNoneCrossesARow)
{
    std::vector<EventNpcView> views;
    std::vector<EventNpcView> longer;
    for (auto& [name, view] : StatesOf<TypeParam>())
    {
        views.push_back(view);
        view.title = Longer(view.title);
        for (std::string& line : view.story)
            line = Longer(line);
        for (Events::EventRowView& row : view.rows)
            row.text.text = Longer(row.text.text);
        longer.push_back(std::move(view));
        // The states differ in what is lit.
        if (views.size() == 2)
            break;
    }
    const auto check = [](const DrawnWindow& drawn, const EventPlaces& places)
    {
        std::vector<Box> rows;
        for (const LayoutBox& row : places.numbered)
            rows.push_back(BoxOf(row));
        ExpectNoTextCrosses(drawn, rows);
        constexpr Box Story{9.0f, 31.0f, 181.0f, 179.0f};
        const std::array<Box, 1> story{Story};
        ExpectNoTextCrosses(drawn, story);
        EXPECT_FALSE(TextsIn(drawn, Story).empty());
    };
    this->ExpectWholeTextsOf(views, false, BesideWindow, check);
    this->ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

// A row that the hero's level enters is not as the others, and each answers to the mouse, but a castle's shut one.
TYPED_TEST(ExampleEventEntryTest, TheRowOfTheHerosLevelStandsOut)
{
    // The scene has a host of its own, and the process one RmlUi.
    EventNpcView view = StatesOf<TypeParam>().front().second;
    ExampleShop<TypeParam> window(FullHd);
    ASSERT_TRUE(window.Opened());
    for (Events::EventRowView& row : view.rows)
    {
        row.kind = "normal";
        row.open = false;
    }
    const DrawnWindow shut = window.Draw(view);
    const std::vector<LayoutBox> rows = window.Layout().numbered;
    const ButtonLook quiet = LookOf(shut, rows.front());
    for (std::size_t row = 0; row < rows.size(); ++row)
    {
        SCOPED_TRACE(row);
        EXPECT_EQ(LookOf(shut, rows[row]), quiet);
        EventNpcView open = view;
        open.rows[row].open = true;
        const DrawnWindow entered = window.Draw(open);
        ExpectOnlyItChanges(shut, entered, rows, row);
        for (EventNpcView* const hovered : {&open, &view})
        {
            const DrawnWindow before = window.Draw(*hovered);
            hovered->rows[row].kind = "encima";
            ExpectOnlyItChanges(before, window.Draw(*hovered), rows, row);
            hovered->rows[row].kind = "normal";
        }
    }
}

struct HeroCase
{
    std::string_view state;
    std::vector<std::size_t> open;
};

template <typename Document> void ExpectTheOpenRows(const std::vector<HeroCase>& cases)
{
    for (const HeroCase& one : cases)
        EXPECT_EQ(OpenRowsOf(StateOf<Document>(one.state)), one.open) << one.state;
}

// A square's levels are the knight's or, for a Magic Gladiator, 20 less.
TEST(ExampleEventsTest, TheGameSaysWhichRowsAreOfTheHerosLevel)
{
    ExpectTheOpenRows<SquareDocument>({{"plaza-caballero", {0}}, {"plaza-gladiador", {0}}});
    ExpectTheOpenRows<CastleDocument>({{"castillo-nivel-5-cerrados", {}},
                                       {"castillo-nivel-15", {0}},
                                       {"castillo-nivel-270", {4}},
                                       {"castillo-nivel-400", {6}}});
}

using ExampleChipsTest = ExampleShopTest<ChipDocument>;
using ChipWindow = ExampleShop<ChipDocument>;

// The window's places that take the mouse, and the two items'.
std::vector<Box> PlacesOf(const EventPlaces& places)
{
    std::vector<Box> boxes;
    for (const std::optional<LayoutBox>& zone : {places.button, places.confirm, places.close})
    {
        if (zone.has_value())
            boxes.push_back(BoxOf(*zone));
    }
    return boxes;
}

TEST_F(ExampleChipsTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    const auto states = StatesOf<ChipDocument>();
    ASSERT_FALSE(states.empty());
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        ChipWindow window(screen);
        ASSERT_TRUE(window.Opened());
        for (const auto& [name, view] : states)
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = window.Draw(view);
            const EventPlaces& places = window.Layout();
            EXPECT_EQ(places.window, (LayoutBox{450, 0, 190, 433}));
            const bool isSerial = view.type == "serie";
            EXPECT_EQ(places.button.has_value(), !isSerial);
            EXPECT_EQ(places.confirm.has_value(), isSerial);
            ASSERT_TRUE(places.close.has_value());
            EXPECT_NE(ArtOn(drawn, BoxOf(*places.close)), nullptr);
            if (isSerial)
                ExpectTheButton(drawn, *places.confirm);
            else if (!view.buttonText.empty())
                ExpectTheButton(drawn, *places.button);
            ASSERT_EQ(places.numbered.size(), 2u);
            for (const LayoutBox& item : places.numbered)
            {
                EXPECT_EQ(item.width, 20);
                EXPECT_EQ(item.height, 20);
            }
            ExpectApartInside(PlacesOf(places), BesideWindow);
        }
        window.ExpectTheExamplesOwnFiles("fichas");
    }
}

// Every state's texts, the most chips and the longest answer, and the same 40 % longer. The story is one paragraph.
TEST_F(ExampleChipsTest, EveryTextIsWholeAndApart)
{
    std::vector<EventChipView> views;
    std::vector<EventChipView> longer;
    for (const char* state : {"rena-3-fichas", "piedra-sin-fichas", "muto", "tipo-5", "serie-resultado-gris"})
    {
        EventChipView view = StateOf<ChipDocument>(state);
        // What is typed has its own test.
        view.field.reset();
        if (view.type != "serie")
            view.counts = {"x64", "x65535"};
        views.push_back(view);
        for (std::string* text : {&view.title, &view.buttonText, &view.confirmText, &view.result})
            *text = Longer(*text);
        for (std::string& text : view.texts)
            text = Longer(text);
        for (std::string& text : view.serialTexts)
            text = Longer(text);
        longer.push_back(std::move(view));
    }
    const auto check = [](const DrawnWindow& drawn, const EventPlaces& places)
    {
        std::vector<Box> boxes = PlacesOf(places);
        // The items, which cover what is under them, but not of a type without counts.
        if (places.button.has_value())
        {
            for (const LayoutBox& item : places.numbered)
                boxes.push_back(BoxOf(item));
        }
        ExpectNoTextCrosses(drawn, boxes);
        ExpectTextsApart(drawn);
    };
    ExpectWholeTextsOf(views, false, BesideWindow, check);
    ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

// The cross has only its drawing, so it keeps the game's help.
TEST_F(ExampleChipsTest, TheCrossHasItsHelp)
{
    std::vector<EventChipView> views{StateOf<ChipDocument>("rena-ayuda-de-cerrar")};
    ASSERT_TRUE(views.front().closeHelp.shown);
    views.push_back(views.front());
    views.back().closeHelp = Longer(views.back().closeHelp);
    ExpectWholeTextsOf(views, false, BesideWindow, [](const DrawnWindow&, const EventPlaces&) {});
}

// The two buttons say their state: off without chips, under the mouse and pressed.
TEST_F(ExampleChipsTest, EachButtonSaysItsState)
{
    EventChipView chips = StateOf<ChipDocument>("rena-3-fichas");
    EventChipView serial = StateOf<ChipDocument>("serie-vacia");
    ChipWindow window(FullHd);
    ASSERT_TRUE(window.Opened());
    std::vector<ButtonLook> looks;
    for (const char* state : {"normal", "sin-fichas", "apretado"})
    {
        chips.button = state;
        chips.counts[0] = chips.button == "sin-fichas" ? "x0" : "x3";
        const DrawnWindow drawn = window.Draw(chips);
        looks.push_back(LookOf(drawn, window.Layout().button.value_or(LayoutBox{})));
    }
    for (const char* state : {"normal", "encima", "apretado"})
    {
        serial.confirm = state;
        const DrawnWindow drawn = window.Draw(serial);
        looks.push_back(LookOf(drawn, window.Layout().confirm.value_or(LayoutBox{})));
    }
    for (std::size_t first : {0u, 3u})
    {
        EXPECT_NE(looks[first], looks[first + 1]);
        EXPECT_NE(looks[first], looks[first + 2]);
        EXPECT_NE(looks[first + 1], looks[first + 2]);
    }
}

// A click waits one step with `button` at "apretado": without chips the button stays off and the foot does not change.
TEST_F(ExampleChipsTest, WithoutChipsAClickChangesNothing)
{
    for (const char* state : {"rena-sin-fichas", "piedra-sin-fichas"})
    {
        SCOPED_TRACE(state);
        EventChipView view = StateOf<ChipDocument>(state);
        ASSERT_EQ(view.counts[0], "x0");
        ChipWindow window(FullHd);
        ASSERT_TRUE(window.Opened());
        view.button = "sin-fichas";
        const DrawnWindow before = window.Draw(view);
        const LayoutBox button = window.Layout().button.value_or(LayoutBox{});
        view.button = "apretado";
        const DrawnWindow clicked = window.Draw(view);
        EXPECT_EQ(LookOf(clicked, button), LookOf(before, button));
        ExpectTheSameTexts(before, clicked);
    }
}

// The exchange (`muto`) counts only what is registered, in the second row; the Rena has its chips too.
TEST_F(ExampleChipsTest, TheExchangeHasOnlyTheSecondCount)
{
    constexpr Box First{9.0f, 265.0f, 181.0f, 305.0f};
    constexpr Box Second{9.0f, 311.0f, 181.0f, 351.0f};
    // The states come from a game with a host of its own: before the window's.
    const EventChipView rena = StateOf<ChipDocument>("rena-3-fichas");
    const EventChipView muto = StateOf<ChipDocument>("muto");
    ChipWindow window(FullHd);
    ASSERT_TRUE(window.Opened());
    const DrawnWindow chips = window.Draw(rena);
    EXPECT_EQ(TextsIn(chips, First).size(), 2u) << "its name and how many";
    EXPECT_EQ(TextsIn(chips, Second).size(), 2u);
    const DrawnWindow exchange = window.Draw(muto);
    EXPECT_TRUE(TextsIn(exchange, First).empty());
    EXPECT_EQ(TextsIn(exchange, Second).size(), 1u) << "how many, without a name";
}

// What is typed is in its field, with the twelve letters the game takes.
TEST_F(ExampleChipsTest, WhatIsTypedIsInItsField)
{
    constexpr Box Field{9.0f, 182.0f, 181.0f, 202.0f};
    EventChipView view = StateOf<ChipDocument>("serie-12-letras");
    ASSERT_TRUE(view.field.has_value());
    view.field->text = "WWWWWWWWWWWW";
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        ChipWindow window(screen);
        ASSERT_TRUE(window.Opened());
        const std::vector<DrawnPiece> typed = TextsIn(window.Draw(view), Field);
        ASSERT_EQ(typed.size(), 1u);
        EXPECT_TRUE(IsInside(typed.front().box, Field, 0.0f)) << ::testing::PrintToString(typed.front().box);
        EXPECT_EQ(typed.front().glyphs, 12u);
    }
}
} // namespace
} // namespace Client::GameGui
