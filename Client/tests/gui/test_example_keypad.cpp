#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Warehouse/KeypadView.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/ChaosFamilyDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The example skin's keypad, on the Hud canvas: a box for each digit it wants and a dot for each one typed, each key
// and button where the zone that takes its click is, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Kernel::KeypadLayout;
using Warehouse::KeyLook;
using Warehouse::KeypadView;

using ExampleKeypadTest = ExampleShopTest<Tests::KeypadDocument>;
using Keypad = ExampleShop<Tests::KeypadDocument>;

constexpr Box Window{50.0f, 96.0f, 210.0f, 340.0f};
constexpr Box DigitBoxes{63.0f, 153.0f, 197.0f, 171.0f};
constexpr Box TitleLine{58.0f, 125.0f, 202.0f, 126.0f};

// The places the skin gives the game, on its canvas: a telephone's.
KeypadLayout ExampleLayout()
{
    constexpr std::size_t Columns = 3;
    constexpr std::size_t LastRow = 9;
    KeypadLayout layout;
    for (std::size_t key = 0; key < layout.keys.size(); ++key)
    {
        // The tenth digit is under the middle column, and the one that erases at its right.
        const std::size_t place = key < LastRow ? key : key + 1;
        layout.keys.at(key) = {66 + static_cast<std::int32_t>(place % Columns) * 44,
                               179 + static_cast<std::int32_t>(place / Columns) * 27, 40, 24};
    }
    layout.ok = {66, 303, 62, 20};
    layout.cancel = {132, 303, 62, 20};
    return layout;
}

// The boxes of digits with a dot, or without one: the wells between the prompt and the keys.
std::size_t ArtOf(const DrawnWindow& drawn, float width)
{
    constexpr Box Digits{50.0f, 150.0f, 210.0f, 175.0f};
    constexpr float Near = 1.0f;
    return static_cast<std::size_t>(std::ranges::count_if(
        drawn.art, [width, &Digits](const DrawnPiece& piece)
        { return IsInside(piece.box, Digits, 0.0f) && std::abs(piece.box.right - piece.box.left - width) < Near; }));
}
std::size_t WellsOf(const DrawnWindow& drawn)
{
    constexpr float WellWidth = 16.0f;
    // Each has its inside and its edge.
    return ArtOf(drawn, WellWidth) / 2;
}
std::size_t DotsOf(const DrawnWindow& drawn)
{
    constexpr float DotWidth = 6.0f;
    return ArtOf(drawn, DotWidth);
}

TEST_F(ExampleKeypadTest, EveryStateIsDrawnWithEachKeyOverItsZone)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Keypad keypad(screen, Render::Canvas::Hud);
        ASSERT_TRUE(keypad.Opened());
        for (const auto& [name, view] : RecordedViews())
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = keypad.Draw(view);
            EXPECT_EQ(keypad.Layout(), ExampleLayout());
            const std::span digits = std::span(keypad.Layout().keys).first(keypad.Layout().keys.size() - 1);
            for (const Kernel::LayoutBox& key : digits)
                ExpectTheButton(drawn, key);
            EXPECT_NE(ArtOn(drawn, BoxOf(keypad.Layout().keys.back())), nullptr);
            ExpectTheButton(drawn, keypad.Layout().ok);
            ExpectTheButton(drawn, keypad.Layout().cancel);
        }
        keypad.ExpectTheExamplesOwnFiles("teclado");
    }
}

TEST_F(ExampleKeypadTest, TheKeysAreInTheWindowAndApart)
{
    const KeypadLayout layout = ExampleLayout();
    std::vector<Box> places{BoxOf(layout.ok), BoxOf(layout.cancel)};
    for (const Kernel::LayoutBox& key : layout.keys)
        places.push_back(BoxOf(key));
    ExpectApartInside(places, Window);
}

TEST_F(ExampleKeypadTest, EveryTextIsWholeAndApart)
{
    std::vector<KeypadView> views;
    std::vector<KeypadView> longer;
    for (auto& [name, view] : RecordedViews())
    {
        if (!name.starts_with("teclado-modo-"))
            continue;
        views.push_back(view);
        view.title = Longer(view.title);
        view.prompt = Longer(view.prompt);
        longer.push_back(view);
    }
    ASSERT_FALSE(views.empty());
    const auto check = [](const DrawnWindow& drawn, const KeypadLayout& layout)
    {
        ExpectTextsApart(drawn);
        std::vector<Box> places{TitleLine, DigitBoxes, BoxOf(layout.ok), BoxOf(layout.cancel)};
        for (const Kernel::LayoutBox& key : layout.keys)
            places.push_back(BoxOf(key));
        ExpectNoTextCrosses(drawn, places);
    };
    ExpectWholeTextsOf(views, false, Window, check, Render::Canvas::Hud);
    ExpectWholeTextsOf(longer, true, Window, check, Render::Canvas::Hud);
}

// As many boxes as digits the game wants, and a dot in each one typed.
TEST_F(ExampleKeypadTest, ADotForEachDigitTyped)
{
    constexpr float ShortBar = 52.0f;
    constexpr float LongBar = 91.0f;
    constexpr std::size_t ShortLength = 4;
    constexpr std::size_t LongLength = 7;
    Keypad keypad(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(keypad.Opened());
    KeypadView view = ViewNamed("teclado-escrito-4");
    EXPECT_EQ(view.barWidth, ShortBar);
    EXPECT_GT(ViewNamed("teclado-personal-escrito-4").barWidth, ShortBar);
    for (const auto& [bar, length] : {std::pair{ShortBar, ShortLength}, std::pair{LongBar, LongLength}})
    {
        view.barWidth = bar;
        for (std::size_t typed = 0; typed <= length; ++typed)
        {
            SCOPED_TRACE(typed);
            view.stars = std::string(typed, '*');
            const DrawnWindow drawn = keypad.Draw(view);
            EXPECT_EQ(WellsOf(drawn), length);
            EXPECT_EQ(DotsOf(drawn), typed);
        }
    }
}

// "Aceptar" is off until every digit is typed, and the mouse lights the one key it is over.
TEST_F(ExampleKeypadTest, EachKeySaysItsState)
{
    Keypad keypad(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(keypad.Opened());
    const KeypadView quiet = ViewNamed("teclado-escrito-4");
    const DrawnWindow before = keypad.Draw(quiet);
    std::vector<Kernel::LayoutBox> buttons(keypad.Layout().keys.begin(), keypad.Layout().keys.end());
    buttons.push_back(keypad.Layout().ok);
    buttons.push_back(keypad.Layout().cancel);
    for (std::size_t key = 0; key < quiet.keys.size(); ++key)
    {
        for (const KeyLook look : {KeyLook::Hovered, KeyLook::Pressed})
        {
            KeypadView view = quiet;
            view.keys.at(key).look = look;
            ExpectOnlyItChanges(before, keypad.Draw(view), buttons, key);
        }
    }
    const std::size_t accept = quiet.keys.size();
    KeypadView view = quiet;
    view.okHovered = true;
    ExpectOnlyItChanges(before, keypad.Draw(view), buttons, accept);
    view = quiet;
    view.cancelHovered = true;
    ExpectOnlyItChanges(before, keypad.Draw(view), buttons, accept + 1);
    view = quiet;
    view.stars = "***";
    ExpectOnlyItChanges(before, keypad.Draw(view), buttons, accept);
}
} // namespace
} // namespace Client::GameGui
