#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Events/EventWindowView.h"
#include "support/PortedOldEdit.h"
#include "support/BarArt.h"
#include "support/EventDocuments.h"
#include "support/EventScenes.h"
#include "support/FileBytes.h"
#include "support/FontRecord.h"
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
#include "Ui/OldWindowBase.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingSink.h"
#include <ranges>
#include "Render/TextureSlot.h"
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <set>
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
    // The EDIT's draws before this one: 13 is in the blink's off half (+0x80 % 24 >= 12).
    std::int32_t draws = 0;
    bool caretOn = true;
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
    edit.draws = one.draws;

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
    const Ui::OldWindowDrawContext drawing{.screen = sprites.Screen(),
                                           .measure = drawer,
                                           .dcFont = font,
                                           .textColors = colors,
                                           .arrowHeld = one.arrowHeld};
    // An arrow held leaves the count at 0 for the next draw, which is the one with the caret.
    static_cast<void>(Ui::ViewOfTheEdit(edit, true, drawing));
    view.field = Ui::ViewOfTheEdit(edit, true, drawing);
    ASSERT_EQ(view.field->caretColumn >= 0, one.caretOn) << view.field->caretColumn;
    ASSERT_EQ(view.field->firstColumn > 0, one.scrolled) << view.field->firstColumn;
    Client::Tests::DrawTheShownEdit(sprites, drawing, drawer, edit, *view.field, true);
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

// The fonts of the texts a window draws for `views`, on a host of its own: it asks each text's ink once.
std::set<std::string> FontsOf(Events::EventWindowLayer layer, const Events::EventWindowViews& views)
{
    Tests::FontRecord fonts;
    Tests::EventWindowsRig windows(Xga, nullptr, std::string(Gui::Season1Skin), fonts.Letters());
    EXPECT_NE(windows.windows, nullptr);
    if (windows.windows != nullptr)
        windows.Ports().show(layer, views);
    return fonts.Drawn();
}

// An NPC window with every text shown, each its own, so that each is told apart.
Events::EventNpcView NpcViewOfEveryText()
{
    Events::EventNpcView view;
    view.title = "title";
    view.rows = {{.text = {.text = "first row"}, .kind = "normal"}, {.text = {.text = "lit row"}, .kind = "encima"}};
    view.story = {"first line", "second line"};
    return view;
}

// The chips' window of `type` with every text it shows, each its own.
Events::EventChipView ChipViewOfEveryText(const std::string& type, const std::string& button)
{
    Events::EventChipView view;
    view.x = 450;
    view.type = type;
    view.title = "title";
    view.button = button;
    view.buttonText = "button";
    view.texts = {"story 0", "story 1", "story 2", "story 3", "label 0", "label 1"};
    view.counts = {"count 0", "count 1"};
    view.closeHelp = {.shown = true, .text = "close help"};
    return view;
}

// The fonts every type of the chips' window shares: the title, the type's texts and the help in the normal font, the
// labels in bold and the counts in the big one.
std::set<std::string> ChipFonts(const std::set<std::string>& own)
{
    std::set<std::string> fonts{"normal: title",    "normal: story 0",    "normal: story 1", "normal: story 2",
                                "normal: story 3",  "normal: close help", "bold: label 0",   "bold: label 1",
                                "bigbold: count 0", "bigbold: count 1"};
    fonts.insert(own.begin(), own.end());
    return fonts;
}

// The fonts the ported drawing used (0x5f5916, 0x5f5e01): the fake letters and their measures are the same in every
// font, so neither the vertices nor the pixels tell one.
TEST(Season1EventsTest, EachTextHasThePortedWindowsFont)
{
    const Events::EventNpcView view = NpcViewOfEveryText();
    for (const Events::EventWindowLayer layer :
         {Events::EventWindowLayer::DevilSquare, Events::EventWindowLayer::BloodCastle})
    {
        SCOPED_TRACE(static_cast<int>(layer));
        EXPECT_EQ(FontsOf(layer, {.npc = &view}),
                  (std::set<std::string>{"bold: title", "bold: first row", "bold: lit row", "normal: first line",
                                         "normal: second line"}));
    }
}

// A window of the chips' and one of its button's looks, with the font that look gives the button's text ("" where
// the window writes no text on it).
struct ChipLook
{
    std::string type;
    std::string button;
    std::string font;
};

// 0x5f6550: the types' buttons, in each of their looks.
TEST(Season1EventsTest, EachChipsTextHasThePortedWindowsFont)
{
    for (const ChipLook& look :
         {ChipLook{"rena", "normal", "bold"}, ChipLook{"rena", "sin-fichas", "normal"},
          ChipLook{"rena", "apretado", "normal"}, ChipLook{"piedra", "normal", "bold"},
          ChipLook{"piedra", "sin-fichas", "normal"}, ChipLook{"piedra", "apretado", "normal"},
          ChipLook{"muto", "normal", "normal"}, ChipLook{"muto", "apretado", "normal"},
          // Window 5 has the button's art and no text on it.
          ChipLook{"fondo", "normal", ""}, ChipLook{"fondo", "sin-fichas", ""}, ChipLook{"fondo", "apretado", ""}})
    {
        SCOPED_TRACE(look.type + " " + look.button);
        Events::EventChipView view = ChipViewOfEveryText(look.type, look.button);
        std::set<std::string> own;
        if (look.font.empty())
            view.buttonText.clear();
        else
            own.insert(look.font + ": button");
        EXPECT_EQ(FontsOf(Events::EventWindowLayer::Chips, {.chips = &view}), ChipFonts(own));
    }
}

// The serial entry's texts, its confirm button in each of its looks and the 9D result.
TEST(Season1EventsTest, EachSerialTextHasThePortedWindowsFont)
{
    for (const char* confirm : {"normal", "encima", "apretado"})
    {
        SCOPED_TRACE(confirm);
        Events::EventChipView serial = ChipViewOfEveryText("serie", "normal");
        serial.serialTexts = {"entry 0", "entry 1", "entry 2", "entry 3"};
        serial.confirm = confirm;
        serial.confirmText = "confirm";
        serial.result = "result";
        serial.resultKind = "claro";
        EXPECT_EQ(FontsOf(Events::EventWindowLayer::Chips, {.chips = &serial}),
                  ChipFonts({"normal: entry 0", "normal: entry 1", "normal: entry 2", "bold: entry 3",
                             "normal: confirm", "bold: result"}));
    }
}

// The document's mu-edit is the game's EDIT: its caret on and off, its selection, with an arrow held and scrolled.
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
              EditCase{.name = "caret off", .anchor = 7, .caret = 7, .draws = 13, .caretOn = false},
              EditCase{
                  .name = "held arrow", .anchor = 60, .caret = 60, .arrowHeld = true, .scrolled = true, .draws = 13},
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
