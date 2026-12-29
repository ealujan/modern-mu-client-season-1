#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/InventoryWindows.h"
#include "Hud/InventoryView.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/ItemMarks.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/InventoryScenes.h"
#include "support/InventoryViews.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's inventory (skins Task 8): its two documents draw every state of the inventory's recording with the
// skin's own art and letters, each control where the zone that takes its click is, and no text outside the window.
namespace Client::GameGui
{
namespace
{
using Hud::InventoryLayer;
using Kernel::LayoutBox;
using Tests::InventoryState;
using Ui::ItemMark;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr float WindowWidth = 190.0f;
constexpr float WindowHeight = 433.0f;
// How far, in reference units, an edge may be from its zone's: it falls on a pixel.
constexpr float Near = 0.7f;
constexpr std::size_t HelmSlot = 2;
constexpr std::size_t ArmorSlot = 3;
// The pendant and the two rings.
constexpr std::size_t FirstJewelSlot = 9;

// The places the skin gives the game, from the window's corner.
Kernel::InventoryLayout ExampleLayout()
{
    Kernel::InventoryLayout layout;
    layout.grid = {15, 193, 160, 160};
    layout.equipment = {{{9, 77, 40, 60},
                         {97, 77, 40, 60},
                         {53, 33, 40, 40},
                         {53, 77, 40, 60},
                         {53, 141, 40, 40},
                         {9, 141, 40, 40},
                         {97, 141, 40, 40},
                         {97, 33, 84, 40},
                         {9, 33, 40, 40},
                         {141, 73, 40, 34},
                         {141, 109, 40, 34},
                         {141, 145, 40, 34}}};
    layout.close = {163, 5, 19, 19};
    layout.npcClose = layout.close;
    layout.repair = {9, 365, 84, 20};
    layout.shop = {97, 365, 84, 20};
    layout.setLabel = {80, 8, 76, 15};
    return layout;
}

constexpr Box TheWindow{0.0f, 0.0f, WindowWidth, WindowHeight};

Box BoxOf(const LayoutBox& zone)
{
    return {static_cast<float>(zone.left), static_cast<float>(zone.top), static_cast<float>(zone.left + zone.width),
            static_cast<float>(zone.top + zone.height)};
}

// Where a slot's box is drawn: where its zone is, but for the jewels'. The game stands those under their zone's middle,
// so the zone starts 4 over the box and ends 2 before it, for the jewel to be nearer the box's middle.
Box DrawnBoxOf(const Kernel::InventoryLayout& layout, std::size_t slot)
{
    LayoutBox box = layout.equipment[slot];
    if (slot >= FirstJewelSlot)
    {
        box.top += 4;
        box.height = 32;
    }
    return BoxOf(box);
}

Box CellOf(const LayoutBox& grid, std::size_t column, std::size_t row)
{
    constexpr float CellSize = 20.0f;
    const float left = static_cast<float>(grid.left) + CellSize * static_cast<float>(column);
    const float top = static_cast<float>(grid.top) + CellSize * static_cast<float>(row);
    return {left, top, left + CellSize, top + CellSize};
}

using Pieces = std::vector<DrawnPiece>;

// The first piece of `kind` over `box`, edge to edge.
Pieces::const_iterator PieceOver(const Pieces& pieces, PieceKind kind, const Box& box)
{
    return std::ranges::find_if(pieces, [&](const DrawnPiece& piece)
                                { return piece.kind == kind && AreNear(piece.box, box, Near); });
}

bool HasOver(const Pieces& pieces, PieceKind kind, const Box& box)
{
    return PieceOver(pieces, kind, box) != pieces.end();
}

bool HasInside(const Pieces& pieces, PieceKind kind, const Box& box)
{
    return std::ranges::any_of(pieces, [&](const DrawnPiece& piece)
                               { return piece.kind == kind && IsInside(piece.box, box, Near); });
}

// What is drawn over `box`: each piece's texture and color.
std::vector<std::pair<std::optional<std::uint16_t>, glm::vec4>> LookOf(const Pieces& pieces, const Box& box)
{
    std::vector<std::pair<std::optional<std::uint16_t>, glm::vec4>> look;
    for (const DrawnPiece& piece : pieces)
    {
        if (IsInside(piece.box, box, Near))
            look.emplace_back(piece.texture ? std::optional(piece.texture->value) : std::nullopt, piece.color);
    }
    return look;
}

// The two documents of the example on a host of their own.
class ExampleOnScreen
{
public:
    explicit ExampleOnScreen(Core::PixelSize screen)
        : m_documents(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example)),
          m_right(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right)), m_screen(screen),
          m_windows(m_documents.OpenWindows<InventoryWindows>())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_windows != nullptr;
    }

    [[nodiscard]] Hud::InventoryPlace Place(const Hud::InventoryView& view) const
    {
        const std::optional<Hud::InventoryPlace> place = m_windows->Place(view, m_right);
        EXPECT_TRUE(place.has_value());
        return place.value_or(Hud::InventoryPlace{});
    }

    // What the window draws of `view`, from its corner.
    [[nodiscard]] Pieces DrawTheWindow(const Hud::InventoryView& view)
    {
        const Hud::InventoryPlace place = Place(view);
        return Draw(InventoryLayer::Window, view, {static_cast<float>(place.x), static_cast<float>(place.y)});
    }

    // What the numbers draw of `view`, from the grid's corner.
    [[nodiscard]] Pieces DrawTheNumbers(const Hud::InventoryView& view)
    {
        return Draw(InventoryLayer::Numbers, view, {view.gridLeft, view.gridTop});
    }

    // The color of a texture's middle.
    [[nodiscard]] glm::vec3 MiddleOf(Render::TextureSlot slot) const
    {
        constexpr float Whole = 255.0f;
        const auto found = m_documents.store.Find(slot);
        if (!found.has_value())
            return glm::vec3(0.0f);
        const Data::Textures::Texture& texture = found->texture;
        const auto at = static_cast<std::size_t>(4 * (texture.height / 2 * texture.width + texture.width / 2));
        return glm::vec3(texture.pixels[at], texture.pixels[at + 1], texture.pixels[at + 2]) / Whole;
    }

    void ExpectTheExamplesOwnFiles() const
    {
        GameGui::ExpectTheExamplesOwnFiles(*m_documents.host, InventoryDocuments);
        Tests::ExpectNoWarning(m_documents.sink);
    }

private:
    [[nodiscard]] Pieces Draw(InventoryLayer layer, const Hud::InventoryView& view, glm::vec2 corner)
    {
        m_windows->Show(layer, view, m_right);
        m_documents.list.ClearCommands();
        m_windows->Draw(layer, m_right, m_documents.list);
        Pieces pieces;
        for (const Tests::GuiPiece& drawn : Tests::PiecesOf(m_documents.list))
        {
            if (drawn.vertices.empty())
                continue;
            DrawnPiece piece = PieceOn(drawn, m_right, m_screen, corner);
            piece.kind = KindOf(piece.texture);
            pieces.push_back(std::move(piece));
        }
        return pieces;
    }

    [[nodiscard]] PieceKind KindOf(std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return PieceKind::Flat;
        const auto texture = m_documents.store.Find(*slot);
        return texture.has_value() && IsOneOf(m_art, texture->texture) ? PieceKind::Art : PieceKind::Letters;
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Tests::SkinDocuments m_documents;
    Render::CanvasTransform m_right;
    Core::PixelSize m_screen;
    std::unique_ptr<InventoryWindows> m_windows;
};

// The places that take a press, by name.
std::vector<std::pair<std::string, Box>> PressedPlaces(const Kernel::InventoryLayout& layout)
{
    std::vector<std::pair<std::string, Box>> places{{"grid", BoxOf(layout.grid)},
                                                    {"close", BoxOf(layout.close)},
                                                    {"repair", BoxOf(layout.repair)},
                                                    {"shop", BoxOf(layout.shop)},
                                                    {"setLabel", BoxOf(layout.setLabel)}};
    for (std::size_t slot = 0; slot < layout.equipment.size(); ++slot)
        places.emplace_back(std::format("equipment {}", slot), BoxOf(layout.equipment[slot]));
    return places;
}

// Each control of `view` is drawn over the place that takes its click.
void ExpectTheControls(const Hud::InventoryView& view, const Kernel::InventoryLayout& layout, const Pieces& pieces)
{
    for (std::size_t slot = 0; slot < layout.equipment.size(); ++slot)
        EXPECT_EQ(HasOver(pieces, PieceKind::Art, DrawnBoxOf(layout, slot)), slot != HelmSlot || view.helmetShown)
            << "equipment " << slot;
    for (std::size_t cell = 0; cell < view.cells.size(); ++cell)
        EXPECT_TRUE(HasOver(pieces, PieceKind::Flat,
                            CellOf(layout.grid, cell % Kernel::InventoryColumns, cell / Kernel::InventoryColumns)))
            << "cell " << cell;
    EXPECT_EQ(HasInside(pieces, PieceKind::Art, BoxOf(layout.close)), view.closeShown);
    for (const LayoutBox& button : {layout.repair, layout.shop})
    {
        EXPECT_TRUE(HasOver(pieces, PieceKind::Art, BoxOf(button)));
        EXPECT_TRUE(HasInside(pieces, PieceKind::Letters, BoxOf(button)));
    }
    EXPECT_TRUE(HasInside(pieces, PieceKind::Letters, BoxOf(layout.setLabel)));
}

class ExampleInventoryTest : public Tests::GoldenDataTest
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

    [[nodiscard]] Hud::InventoryView ViewOf(std::string_view name, Core::PixelSize screen = Xga,
                                            InventoryLayer layer = InventoryLayer::Window) const
    {
        const auto state = std::ranges::find(Tests::InventoryStates, name, &InventoryState::name);
        EXPECT_NE(state, Tests::InventoryStates.end()) << name;
        return state == Tests::InventoryStates.end() ? Hud::InventoryView{}
                                                     : Tests::InventoryViewOf(m_data, *state, screen, layer);
    }

    void ExpectEveryStateOn(Core::PixelSize screen)
    {
        ExampleOnScreen example(screen);
        ASSERT_TRUE(example.Opened());
        for (const InventoryState& state : Tests::InventoryStates)
        {
            SCOPED_TRACE(std::format("{} at {}x{}", state.name, screen.width, screen.height));
            const Hud::InventoryView view = Tests::InventoryViewOf(m_data, state, screen, InventoryLayer::Window);
            const Hud::InventoryPlace place = example.Place(view);
            EXPECT_EQ(place.x, view.neighborOpen ? 260 : 450);
            EXPECT_EQ(place.y, 0);
            EXPECT_EQ(place.layout, ExampleLayout());
            ExpectTheControls(view, place.layout, example.DrawTheWindow(view));
        }
        example.ExpectTheExamplesOwnFiles();
    }

    // Every text of every state on `screen`, each with the longest zen, inside the window.
    void ExpectTheTextsInsideOn(Core::PixelSize screen)
    {
        ExampleOnScreen example(screen);
        ASSERT_TRUE(example.Opened());
        std::size_t texts = 0;
        for (const InventoryState& state : Tests::InventoryStates)
        {
            SCOPED_TRACE(std::format("{} at {}x{}", state.name, screen.width, screen.height));
            Hud::InventoryView view = Tests::InventoryViewOf(m_data, state, screen, InventoryLayer::Window);
            view.zenAmount = "2,000,000,000";
            for (const DrawnPiece& piece : example.DrawTheWindow(view))
            {
                if (piece.kind != PieceKind::Letters)
                    continue;
                ++texts;
                EXPECT_TRUE(IsInside(piece.box, TheWindow, Near)) << ::testing::PrintToString(piece.box);
            }
        }
        // The title, the set's label, the two buttons', the zen and its amount.
        EXPECT_GE(texts, 6 * Tests::InventoryStates.size());
    }

    // The numbers of the potions, 255 the most, and of the bundles.
    void ExpectTheNumbersInTheirCellsOn(Core::PixelSize screen)
    {
        constexpr LayoutBox Grid{0, 0, 160, 160};
        ExampleOnScreen example(screen);
        ASSERT_TRUE(example.Opened());
        const Hud::InventoryView view = ViewOf("potions-and-bundles", screen, InventoryLayer::Numbers);
        std::vector<Box> cells;
        for (const Hud::InventoryCount& count : view.counts)
            cells.push_back(CellOf(Grid, static_cast<std::size_t>(count.column), static_cast<std::size_t>(count.row)));
        ASSERT_GE(cells.size(), 7u);

        const Pieces pieces = example.DrawTheNumbers(view);

        for (const Box& cell : cells)
            EXPECT_TRUE(HasInside(pieces, PieceKind::Letters, cell)) << ::testing::PrintToString(cell);
        for (const DrawnPiece& piece : pieces)
            EXPECT_TRUE(
                std::ranges::any_of(cells, [&piece](const Box& cell) { return IsInside(piece.box, cell, Near); }))
                << ::testing::PrintToString(piece.box);
    }

    Tables::GameData m_data;
};

TEST_F(ExampleInventoryTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    for (const Core::PixelSize screen : Tests::InventoryScreens)
        ExpectEveryStateOn(screen);
}

// The game steps the boxes over the grid's top and the grid from there down, and draws the set's list from the 40 of
// the window: the set's label is over it.
TEST_F(ExampleInventoryTest, ThePressedPlacesAreInTheWindowAndApart)
{
    constexpr std::int32_t SetListTop = 40;
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    const Kernel::InventoryLayout layout = example.Place(ViewOf("busy", FullHdScreen)).layout;

    const std::vector<std::pair<std::string, Box>> places = PressedPlaces(layout);
    for (std::size_t first = 0; first < places.size(); ++first)
    {
        EXPECT_TRUE(IsInside(places[first].second, TheWindow, Near)) << places[first].first;
        for (std::size_t second = first + 1; second < places.size(); ++second)
            EXPECT_FALSE(Overlap(places[first].second, places[second].second))
                << places[first].first << " and " << places[second].first;
    }
    for (const LayoutBox& box : layout.equipment)
        EXPECT_LE(box.top + box.height, layout.grid.top);
    EXPECT_LE(layout.setLabel.top + layout.setLabel.height, SetListTop);
}

TEST_F(ExampleInventoryTest, NoTextLeavesTheWindow)
{
    for (const Core::PixelSize screen : Tests::InventoryScreens)
        ExpectTheTextsInsideOn(screen);
    for (const int percent : {75, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectTheTextsInsideOn(FullHdScreen);
    }
}

// Not one letter less: a text wider than its box ends in dots.
TEST_F(ExampleInventoryTest, TheLongestZenIsWhole)
{
    constexpr std::string_view Longest = "2,000,000,000";
    const Box row{70.0f, 400.0f, 181.0f, 422.0f};
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    Hud::InventoryView view = ViewOf("busy", FullHdScreen);
    view.zenAmount = Longest;

    const Pieces pieces = example.DrawTheWindow(view);

    const auto amount =
        std::ranges::find_if(pieces, [&row](const DrawnPiece& piece)
                             { return piece.kind == PieceKind::Letters && IsInside(piece.box, row, Near); });
    ASSERT_NE(amount, pieces.end());
    EXPECT_EQ(amount->glyphs, Longest.size());
}

TEST_F(ExampleInventoryTest, EachNumberIsInItsCell)
{
    for (const Core::PixelSize screen : Tests::InventoryScreens)
        ExpectTheNumbersInTheirCellsOn(screen);
    for (const int percent : {75, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectTheNumbersInTheirCellsOn(FullHdScreen);
    }
}

// A box says its item's state with its edge and its color, and what it waits for only while it is empty.
TEST_F(ExampleInventoryTest, EachKindHasItsLook)
{
    constexpr std::array<ItemMark, 9> Marks{ItemMark::Normal,   ItemMark::Grey,         ItemMark::Over,
                                            ItemMark::Refused,  ItemMark::Jewel,        ItemMark::Worn,
                                            ItemMark::VeryWorn, ItemMark::NearlyBroken, ItemMark::Broken};
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    const Box armor = BoxOf(ExampleLayout().equipment[ArmorSlot]);
    std::vector<glm::vec4> edges;
    for (const ItemMark mark : Marks)
    {
        Hud::InventoryView view = ViewOf("empty", FullHdScreen);
        view.equipment[ArmorSlot] = mark;
        const Pieces pieces = example.DrawTheWindow(view);
        const auto isTheIcon = [&armor](const DrawnPiece& piece)
        {
            return piece.kind == PieceKind::Art && IsInside(piece.box, armor, Near) &&
                   piece.box.right - piece.box.left < armor.right - armor.left - 2.0f;
        };
        EXPECT_EQ(std::ranges::any_of(pieces, isTheIcon), mark == ItemMark::Normal) << static_cast<int>(mark);
        // The last piece over the box is its edge.
        const auto edge = std::find_if(pieces.rbegin(), pieces.rend(),
                                       [&armor](const DrawnPiece& piece) { return AreNear(piece.box, armor, Near); });
        ASSERT_NE(edge, pieces.rend());
        EXPECT_EQ(std::ranges::find(edges, edge->color), edges.end()) << static_cast<int>(mark);
        edges.push_back(edge->color);
    }
}

// The cells' kinds: empty, with an item, where the held item fits, where it does not and where the jewel goes.
TEST_F(ExampleInventoryTest, EachCellHasItsKindsColor)
{
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    const Box cell = CellOf(ExampleLayout().grid, 3, 4);
    std::vector<glm::vec4> colors;
    for (const ItemMark mark : {ItemMark::Normal, ItemMark::Grey, ItemMark::Over, ItemMark::Refused, ItemMark::Jewel})
    {
        Hud::InventoryView view = ViewOf("empty", FullHdScreen);
        view.cells[3 + 4 * Kernel::InventoryColumns] = {.filled = mark == ItemMark::Grey, .mark = mark};
        const Pieces pieces = example.DrawTheWindow(view);
        const auto drawn = PieceOver(pieces, PieceKind::Flat, cell);
        ASSERT_NE(drawn, pieces.end());
        EXPECT_EQ(std::ranges::find(colors, drawn->color), colors.end()) << static_cast<int>(mark);
        colors.push_back(drawn->color);
    }
}

// The game leaves the mark of an item in the cells after it is gone, as when a shop closes: a cell without one is an
// empty cell. The marks of what is dragged are of any cell.
TEST_F(ExampleInventoryTest, ACellWithoutAnItemIsNotMarkedAsIfItHadOne)
{
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    const Box cell = CellOf(ExampleLayout().grid, 3, 4);
    const auto colorOf = [this, &example, &cell](bool filled, ItemMark mark)
    {
        Hud::InventoryView view = ViewOf("empty", FullHdScreen);
        view.cells[3 + 4 * Kernel::InventoryColumns] = {.filled = filled, .mark = mark};
        const Pieces pieces = example.DrawTheWindow(view);
        const auto drawn = PieceOver(pieces, PieceKind::Flat, cell);
        return drawn == pieces.end() ? glm::vec4(0.0f) : drawn->color;
    };
    EXPECT_EQ(colorOf(false, ItemMark::Grey), colorOf(false, ItemMark::Normal));
    EXPECT_NE(colorOf(true, ItemMark::Grey), colorOf(false, ItemMark::Normal));
    for (const ItemMark mark : {ItemMark::Over, ItemMark::Refused, ItemMark::Jewel})
        EXPECT_EQ(colorOf(false, mark), colorOf(true, mark)) << static_cast<int>(mark);
}

// The light a color gives, by WCAG but with a gamma of 2.
float LuminanceOf(glm::vec3 color)
{
    return 0.2126f * color.r * color.r + 0.7152f * color.g * color.g + 0.0722f * color.b * color.b;
}

// WCAG's contrast of two colors, from 1 to 21.
float ContrastOf(glm::vec3 one, glm::vec3 other)
{
    const auto [least, most] = std::minmax({LuminanceOf(one), LuminanceOf(other)});
    return (most + 0.05f) / (least + 0.05f);
}

// One of the two buttons at the foot: its place and the view's fields that say its state.
struct ButtonFields
{
    using Flag = bool Hud::InventoryView::*;
    using Help = Hud::InventoryHelp Hud::InventoryView::*;

    LayoutBox zone;
    Flag shown = nullptr;
    Help help = nullptr;
    Flag on = nullptr;
};

// The word over the light of a button that is on: WCAG's enhanced contrast, 7 to 1, against the light's middle.
void ExpectTheWordToRead(const ExampleOnScreen& example, const Pieces& pieces, const Box& button, const Box& light)
{
    constexpr float Enhanced = 7.0f;
    const auto lit = PieceOver(pieces, PieceKind::Art, light);
    ASSERT_NE(lit, pieces.end());
    ASSERT_TRUE(lit->texture.has_value());
    const glm::vec3 under = example.MiddleOf(*lit->texture);
    const auto word =
        std::ranges::find_if(pieces, [&button](const DrawnPiece& piece)
                             { return piece.kind == PieceKind::Letters && IsInside(piece.box, button, Near); });
    ASSERT_NE(word, pieces.end());
    EXPECT_GE(ContrastOf(glm::vec3(word->color), under), Enhanced);
}

// Not at hand, at hand, with the mouse over it (and its help) and with its mode or its window on.
TEST_F(ExampleInventoryTest, EachButtonSaysItsState)
{
    const Kernel::InventoryLayout layout = ExampleLayout();
    const std::array<ButtonFields, 2> buttons{
        {{layout.repair, &Hud::InventoryView::repairShown, &Hud::InventoryView::repairHelp,
          &Hud::InventoryView::repairOn},
         {layout.shop, &Hud::InventoryView::shopShown, &Hud::InventoryView::shopHelp, &Hud::InventoryView::shopOpen}}};
    ExampleOnScreen example(FullHdScreen);
    ASSERT_TRUE(example.Opened());
    for (const ButtonFields& button : buttons)
    {
        const Box box = BoxOf(button.zone);
        // The light of a button that is on goes around it.
        const Box light{box.left - 5.0f, box.top - 5.0f, box.right + 5.0f, box.bottom + 5.0f};
        const Box helpBox{box.left, box.top - 20.0f, box.right, box.top};
        const auto lookWith = [&](bool isShown, bool isUnderTheMouse, bool isOn)
        {
            Hud::InventoryView view = ViewOf("empty", FullHdScreen);
            view.*button.shown = isShown;
            view.*button.help = {.shown = isUnderTheMouse, .text = "R"};
            view.*button.on = isOn;
            const Pieces pieces = example.DrawTheWindow(view);
            EXPECT_EQ(HasInside(pieces, PieceKind::Letters, helpBox), isShown && isUnderTheMouse);
            EXPECT_EQ(HasOver(pieces, PieceKind::Art, light), isShown && isOn);
            if (isShown && isOn)
                ExpectTheWordToRead(example, pieces, box, light);
            return LookOf(pieces, light);
        };
        const auto notAtHand = lookWith(false, false, false);
        const auto atHand = lookWith(true, false, false);
        const auto underTheMouse = lookWith(true, true, false);
        const auto on = lookWith(true, false, true);
        EXPECT_NE(notAtHand, atHand);
        EXPECT_NE(atHand, underTheMouse);
        EXPECT_NE(atHand, on);
        EXPECT_NE(underTheMouse, on);
        EXPECT_EQ(lookWith(false, true, true), notAtHand);
    }
}
} // namespace
} // namespace Client::GameGui
