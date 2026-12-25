#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "support/BarArt.h"
#include "support/EventDocuments.h"
#include "support/EventScenes.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"

#include "Core/Log.h"
#include "Core/ILogSink.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindowBase.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"
#include <ranges>
#include "Render/TextureSlot.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

// season1's event NPC windows and chips' window against the ported drawing (events Tasks 4 and 5): each recorded
// state, drawn by the HUD's turn with the documents' port, gives the quads the ported drawing gave, with the colors,
// the art and the blends (data/events/quads.txt, events Task 2).
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

// The view of a state as the documents' port gets it, drawn on a host of its own, against the recorded quads.
void ExpectTheRecordedState(const std::string& name, Core::PixelSize screen, Events::EventWindowLayer layer,
                            const Events::EventWindowViews& views, const std::vector<Tests::RecordedCase>& recorded,
                            const Tests::BarArt& art)
{
    Tests::EventWindowsRig windows(screen);
    ASSERT_NE(windows.windows, nullptr);
    const Events::EventWindowPorts ports = windows.Ports();
    ports.show(layer, views);
    const auto ported = std::ranges::find_if(recorded, [&name, screen](const Tests::RecordedCase& one)
                                             { return one.name == name && one.screen == screen; });
    ASSERT_NE(ported, recorded.end());
    Tests::ExpectTheSameVerticesAsTheRecordedTexts(
        Tests::GuiVertices(windows.documents.list, windows.documents.store, art), ported->vertices);
    Tests::ExpectNoWarning(windows.documents.sink);
}

void ExpectTheStatesOn(Core::PixelSize screen)
{
    const std::vector<Tests::RecordedCase> recorded =
        Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "events" / "quads.txt");
    const Tests::BarArt art(Tests::RepoDataDir(), Tests::EventArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<Tests::EventNpcShown> states = Tests::ShownNpcViews(screen);
    ASSERT_EQ(states.size(), 18u);
    for (const Tests::EventNpcShown& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.state, screen.width, screen.height));
        ExpectTheRecordedState(state.state, screen, state.layer, {.npc = &state.view}, recorded, art);
    }
}

void ExpectTheChipStatesOn(Core::PixelSize screen)
{
    const std::vector<Tests::RecordedCase> recorded =
        Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "events" / "quads.txt");
    const Tests::BarArt art(Tests::RepoDataDir(), Tests::EventArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<Tests::EventChipShown> states = Tests::ShownChipViews(screen);
    ASSERT_EQ(states.size(), 40u);
    for (const Tests::EventChipShown& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.state, screen.width, screen.height));
        ExpectTheRecordedState(state.state, screen, Events::EventWindowLayer::Chips, {.chips = &state.view}, recorded,
                               art);
    }
}

// An EDIT as the serial entry sets it up (0x5f6994..0x5f69c8), with more letters than its 150 units show and room for
// them, so that it can scroll.
Ui::OldEdit ScrollingSerialEdit()
{
    Ui::OldEdit edit;
    edit.base.state = Ui::ShownWindow;
    edit.base.x = 495;
    edit.base.y = 265;
    edit.base.width = 150;
    edit.base.height = 14;
    edit.filter = Ui::UppercaseLettersAndDigitsEdit;
    edit.backgroundColor = Render::PackedColor{};
    edit.text.SetLimit(80);
    edit.text.SetText("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    return edit;
}

struct EditCase
{
    const char* name;
    std::size_t anchor = 0;
    std::size_t caret = 0;
    std::size_t first = 0;
    bool arrowHeld = false;
    bool scrolled = false;
};

// The quads `with` has and `without` does not: the two share what comes before and after them.
std::vector<Tests::DrawnVertex> Added(const std::vector<Tests::DrawnVertex>& with,
                                      const std::vector<Tests::DrawnVertex>& without)
{
    const auto [from, unused] = std::ranges::mismatch(with, without);
    const auto [last, other] = std::ranges::mismatch(with | std::views::reverse, without | std::views::reverse);
    return std::vector<Tests::DrawnVertex>(from, last.base());
}

std::vector<Tests::DrawnVertex> DocumentOf(const Events::EventChipView& view, Core::PixelSize screen,
                                           const Tests::BarArt& art)
{
    Tests::EventWindowsRig windows(screen);
    EXPECT_NE(windows.windows, nullptr);
    windows.Ports().show(Events::EventWindowLayer::Chips, {.chips = &view});
    return Tests::GuiVertices(windows.documents.list, windows.documents.store, art);
}

void ExpectTheFieldAsTheEdit(const EditCase& one, Events::EventChipView view, Core::PixelSize screen,
                             const Tests::BarArt& art)
{
    Ui::OldEdit edit = ScrollingSerialEdit();
    edit.text.Select(one.anchor, one.caret);
    edit.text.ShowFrom(one.first);

    Render::SpriteBatch sprites;
    Tests::FakeGlyphRasterizer letters;
    Tests::FakeTextureStore store;
    Render::Text::TextCache cache{letters, store, Render::FirstGuiTextTextureSlot, Render::GuiTextTextureSlotCount};
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    sprites.Begin(screen);
    sprites.SetCanvas(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right));
    sprites.SetBlend(Render::BlendMode::Alpha);
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext drawing{
        .sprites = sprites, .text = drawer, .dcFont = font, .textColors = colors, .arrowHeld = one.arrowHeld};
    view.field = Ui::ViewOfTheEdit(edit, true, drawing);
    ASSERT_EQ(view.field->firstColumn > 0, one.scrolled) << view.field->firstColumn;
    Ui::OldDraw::DrawTheShownEdit(drawing, edit, *view.field, true);
    const std::vector<Tests::DrawnVertex> ported = Tests::VerticesOf(
        sprites, [&art, &store](std::optional<Render::TextureSlot> slot) { return art.NameOf(store, slot); });

    const std::vector<Tests::DrawnVertex> with = DocumentOf(view, screen, art);
    view.field.reset();
    const std::vector<Tests::DrawnVertex> field = Added(with, DocumentOf(view, screen, art));
    ASSERT_FALSE(ported.empty());
    Tests::ExpectTheSameVerticesAsTheRecordedTexts(field, ported);
}

TEST(Season1EventsTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn(Xga);
}

TEST(Season1EventsTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn(FullHd);
}

TEST(Season1EventsTest, EachChipsStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheChipStatesOn(Xga);
}

TEST(Season1EventsTest, EachChipsStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheChipStatesOn(FullHd);
}

// The document's mu-edit is the game's EDIT: its caret, its selection, with an arrow held and scrolled.
TEST(Season1EventsTest, TheSerialFieldDrawsAsTheEdit)
{
    const Tests::BarArt art(Tests::RepoDataDir(), Tests::EventArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        const std::vector<Tests::EventChipShown> states = Tests::ShownChipViews(screen);
        const auto serial = std::ranges::find(states, std::string("serie-vacia"), &Tests::EventChipShown::state);
        ASSERT_NE(serial, states.end());
        for (const EditCase& one :
             {EditCase{.name = "caret", .anchor = 7, .caret = 7},
              EditCase{.name = "selection", .anchor = 2, .caret = 9},
              EditCase{.name = "held arrow", .anchor = 60, .caret = 60, .arrowHeld = true, .scrolled = true},
              EditCase{.name = "first column", .anchor = 60, .caret = 60, .first = 20, .scrolled = true}})
        {
            SCOPED_TRACE(std::format("{} {}x{}", one.name, screen.width, screen.height));
            ExpectTheFieldAsTheEdit(one, serial->view, screen, art);
        }
    }
}

// contracts.md names the model, its fields and its zones (the whole file is compared in test_options_panel).
TEST(Season1EventsContractTest, TheContractNamesTheEventWindows)
{
    const std::optional<std::vector<char>> bytes =
        Tests::ReadFileBytes(Tests::RepoDataDir().parent_path() / "Interface" / "contracts.md");
    ASSERT_TRUE(bytes.has_value());
    const std::string text(bytes->begin(), bytes->end());
    const std::size_t section = text.find("## eventos");
    ASSERT_NE(section, std::string::npos);
    for (const char* name : {"`title`",    "`rows`",        "text, columns, kind", "`story`",
                             "`type`",     "`button`",      "`buttonText`",        "`texts`",
                             "`counts`",   "`serialTexts`", "`confirm`",           "`confirmText`",
                             "`result`",   "`resultKind`",  "- `ventana`",         "- `cuadro`",
                             "- `puente`", "- `boton`",     "- `confirmar`",       "- `cerrar`",
                             "- `objeto`"})
        EXPECT_NE(text.find(name, section), std::string::npos) << name;
}
} // namespace
} // namespace Client::GameGui
