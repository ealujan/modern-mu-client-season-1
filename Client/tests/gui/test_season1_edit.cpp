#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/TextField.h"
#include "support/PortedOldEdit.h"
#include "support/CodedLetters.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <span>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

// season1's mu-edit against the ported EDIT (social Task 1): campo.rml, bound to the view Ui::ViewOfTheEdit gives a
// field, draws the quads the ported DrawTheOldEdit (support/PortedOldEdit.h) draws for a copy of it, with the colors,
// the letters and the blends.
namespace Client::Gui
{
namespace
{
using Render::Text::FontKind;
using Ui::EditView;
using Ui::OldEdit;
using Ui::TextField;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Resized{1600, 900};
constexpr int InterfacePercent = 150;
// campo.rml's box: 238 × 40 at (60, 100). The ported field is the same.
constexpr std::int32_t FieldX = 60;
constexpr std::int32_t FieldY = 100;
constexpr std::int32_t FieldWidth = 238;
constexpr std::int32_t FieldHeight = 40;
// campo.rml's colors, as the EDIT's +0x9c and +0xa0 hold them (0xAABBGGRR).
constexpr Render::PackedColor TextColor{0xffe0d0c0u};
constexpr Render::PackedColor BackgroundColor{0xff302010u};
constexpr int CaretOff = 12;
// A multiline field's bar, which the ported draw adds after the field and mu-edit leaves to EditBarView (Task 7): two
// arrows, the track's two edges and the thumb's three quads, six vertices each.
constexpr std::size_t BarVertices = 7 * 6;
constexpr std::string_view SixRows = "uno\r\ndos\r\ntres\r\ncuatro\r\ncinco\r\nseis";

// The ported EDIT at campo.rml's place, Windows-1252 bytes in its field.
OldEdit FieldOf(std::string_view bytes, bool masked = false)
{
    OldEdit edit;
    edit.base.id = 5;
    edit.base.x = FieldX;
    edit.base.y = FieldY;
    edit.base.width = FieldWidth;
    edit.base.height = FieldHeight;
    edit.textColor = TextColor;
    edit.backgroundColor = BackgroundColor;
    edit.text = TextField(60, masked, TextField::Charset::Windows1252Xp);
    edit.text.SetEncoded(bytes);
    return edit;
}

// The letter body's shape: rows, three of them in view.
OldEdit RowsOf(std::string_view bytes, Core::PixelSize screen)
{
    OldEdit edit = FieldOf("");
    edit.text = TextField(1000, false, TextField::Charset::Latin1);
    edit.text.SetEncoded(bytes);
    const Tests::CodedLetters letters;
    Ui::MakeTheEditMultiline(edit, letters, FontKind::Normal, screen);
    edit.followCaret = true;
    return edit;
}

struct FieldCase
{
    std::string name;
    // The field as a window made at `screen` has it (the rows that fit are counted then).
    std::function<OldEdit(Core::PixelSize)> make;
    bool focused = true;
    // Whether the ported draw ends in the multiline field's bar.
    bool bar = false;
};

std::vector<FieldCase> Fields()
{
    std::vector<FieldCase> fields;
    fields.push_back({"EmptyAndFocused", [](Core::PixelSize) { return FieldOf(""); }});
    fields.push_back({"LorenciaCaretOn", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Lorencia");
                          edit.text.SetCursor(3);
                          return edit;
                      }});
    fields.push_back({"LorenciaCaretOff", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Lorencia");
                          edit.text.SetCursor(3);
                          edit.draws = CaretOff;
                          return edit;
                      }});
    fields.push_back({"Selection", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Lorencia");
                          edit.text.Select(2, 5);
                          return edit;
                      }});
    fields.push_back({"ScrolledToColumn25", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf(std::string(40, 'a') + "b");
                          edit.text.ShowFrom(25);
                          edit.text.SetCursor(30);
                          return edit;
                      }});
    fields.push_back({"EightMasked", [](Core::PixelSize) { return FieldOf("12345678", true); }});
    fields.push_back({"Accented", [](Core::PixelSize) { return FieldOf("Man\xe1"); }});
    fields.push_back({"ThreeOfSixRows", [](Core::PixelSize screen) { return RowsOf(SixRows, screen); }, true, true});
    fields.push_back(
        {"TwoRowsFewerThanFit", [](Core::PixelSize screen) { return RowsOf("uno\r\ndos", screen); }, true, true});
    fields.push_back({"ASelectionAcrossRows",
                      [](Core::PixelSize screen)
                      {
                          OldEdit edit = RowsOf("uno\r\ndos\r\ntres\r\ncuatro", screen);
                          edit.text.Select(2, 12);
                          return edit;
                      },
                      true, true});
    fields.push_back({"UnfocusedWithASelection",
                      [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Lorencia");
                          edit.text.Select(2, 5);
                          return edit;
                      },
                      false});
    fields.push_back({"BlackUnder", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Lorencia");
                          edit.filter = 8;
                          return edit;
                      }});
    // The bytes Windows-1252 leaves undefined (0x81, 0x8d, 0x8f, 0x90, 0x9d) go through the document and back.
    fields.push_back({"UndefinedBytes",
                      [](Core::PixelSize screen) { return RowsOf("a\x81\r\n\x8d\x8f\x90\x9d", screen); }, true, true});
    // The document counts characters and its text is UTF-8: "ñ" is one byte in the ported field and two in the element.
    fields.push_back({"CaretPastAnEnye", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("Ca\xf1"
                                                 "ada");
                          edit.text.SetCursor(4);
                          return edit;
                      }});
    fields.push_back({"SelectionBetweenAccents", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf("\xc1ngel guardi\xe1n");
                          edit.text.Select(3, 12);
                          return edit;
                      }});
    fields.push_back({"ScrolledPastAccents", [](Core::PixelSize)
                      {
                          OldEdit edit = FieldOf(std::string(40, '\xf1') + "b");
                          edit.text.ShowFrom(25);
                          edit.text.SetCursor(30);
                          return edit;
                      }});
    fields.push_back({"ASelectionAcrossAccentedRows",
                      [](Core::PixelSize screen)
                      {
                          OldEdit edit = RowsOf("ma\xf1"
                                                "ana\r\nma\xf1"
                                                "ana\r\ntres",
                                                screen);
                          edit.text.Select(3, 12);
                          return edit;
                      },
                      true, true});
    return fields;
}

// What a text slot holds, by its letters and its pixels: a slot's number is the cache's, and two caches that draw the
// same texts in the same order give the same numbers, which would hide a text that differs.
Tests::TextureNamer NamerOf(const Tests::FakeTextureStore& store)
{
    return [&store](std::optional<Render::TextureSlot> slot) -> std::string
    {
        if (!slot.has_value())
            return {};
        const auto loaded = store.Find(*slot);
        if (!loaded.has_value())
            return std::format("slot {}", slot->value);
        const std::vector<std::uint8_t>& pixels = loaded->texture.pixels;
        const std::uint64_t hash = Tests::Fnv1a64(std::as_bytes(std::span(pixels)));
        return std::format("text '{}' {}x{} #{:016x}", Tests::DecodedText(loaded->texture), loaded->texture.width,
                           loaded->texture.height, hash);
    };
}

// CodedLetters at a height of the test's choosing: the game's fonts grow with the screen (FontHeightFor), and a field
// keeps the height of "Q" it measured when it was first drawn.
class SizedLetters final : public Render::Text::IGlyphRasterizer
{
public:
    explicit SizedLetters(int height) : m_height(height) {}

    [[nodiscard]] Render::Text::TextExtent Measure(FontKind font, std::string_view text) const override
    {
        return {m_letters.Measure(font, text).width, m_height};
    }

    void DrawInk(FontKind font, std::string_view text, int firstColumn, Render::Text::InkMask ink) const override
    {
        m_letters.DrawInk(font, text, firstColumn, ink);
    }

private:
    Tests::CodedLetters m_letters;
    int m_height;
};

// The letters' height at a screen: 13 rows at 1024 x 768, as CodedLetters, in proportion to the height.
int LetterHeightAt(Core::PixelSize screen)
{
    return Tests::CodedLetters::Height * screen.height / Xga.height;
}

Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
SizedLettersFor(const Render::ScreenLayout& layout)
{
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(
        std::make_unique<SizedLetters>(LetterHeightAt(layout.Screen())));
}

// The ported side: a batch on the canvas, and the letters the game draws with, in CodedLetters.
struct PortedSide
{
    explicit PortedSide(const Render::CanvasTransform& canvas, int letterHeight = Tests::CodedLetters::Height)
        : letters(letterHeight), cache(letters, store), drawer(cache, batch, log)
    {
        batch.Begin(canvas.screen);
        batch.SetCanvas(canvas);
    }

    Ui::OldWindowDrawContext Context()
    {
        return Ui::OldWindowDrawContext{
            .screen = batch.Screen(), .measure = drawer, .dcFont = dcFont, .textColors = colors};
    }

    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    SizedLetters letters;
    Tests::FakeTextureStore store;
    Render::SpriteBatch batch;
    Render::Text::TextCache cache;
    Render::Frame::TextCacheDrawer drawer;
    FontKind dcFont = FontKind::Normal;
    Render::Text::TextColors colors{};
};

class Season1EditTest : public ::testing::Test
{
protected:
    // Once: the model outlives every host Open makes, and a field is bound once.
    Season1EditTest()
    {
        BindTheView();
    }

    void Open(Core::PixelSize screen)
    {
        m_screen = screen;
        auto host = GuiHost::Create(
            GuiServices{.textures = m_store,
                        .clock = m_clock,
                        .log = m_log,
                        .dataRoot = Tests::RepoDataDir(),
                        .skins = m_skins,
                        .fonts = m_sizedFonts ? Render::Frame::RasterizerFactory(SizedLettersFor)
                                              : Render::Frame::RasterizerFactory(Tests::CodedLettersFor)},
            screen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        const auto window = m_host->Open(m_document, m_model, m_units);
        ASSERT_TRUE(window.HasValue()) << window.Error();
        m_window = window.Value();
    }

    void BindTheView()
    {
        m_model.Bind("text", &m_view.text);
        m_model.Bind("masked", &m_view.masked);
        m_model.Bind("multiline", &m_view.multiline);
        m_model.Bind("firstColumn", &m_view.firstColumn);
        m_model.Bind("caretRow", &m_view.caretRow);
        m_model.Bind("caretColumn", &m_view.caretColumn);
        m_model.Bind("selectionStart", &m_view.selectionStart);
        m_model.Bind("selectionEnd", &m_view.selectionEnd);
        m_model.Bind("blackUnder", &m_view.blackUnder);
        m_model.Bind("rowHeight", &m_view.rowHeight);
        m_model.Bind("visibleLines", &m_view.visibleLines);
        m_model.Bind("lineCount", &m_view.lineCount);
    }

    // What the document gives a field after ViewOfTheEdit, and what the ported draw gives a copy of it.
    void ExpectTheSameQuads(const FieldCase& field)
    {
        OldEdit shownEdit = field.make(m_screen);
        OldEdit portedEdit = field.make(m_screen);
        ExpectTheSameQuads(field, shownEdit, portedEdit);
    }

    // The same for two copies of a field that have already been drawn, as they stand now.
    void ExpectTheSameQuads(const FieldCase& field, OldEdit& shownEdit, OldEdit& portedEdit)
    {
        const Render::CanvasTransform canvas = m_units == GuiUnits::AreaPixels
                                                   ? Render::ScreenLayout::For(m_screen).Grown(Render::Canvas::Scene)
                                                   : Tests::HudOf(m_screen);
        const int letterHeight = m_sizedFonts ? LetterHeightAt(m_screen) : Tests::CodedLetters::Height;
        PortedSide viewSide(canvas, letterHeight);
        viewSide.dcFont = m_dcFont;
        m_view = Ui::ViewOfTheEdit(shownEdit, field.focused, viewSide.Context());
        for (const char* name :
             {"text", "masked", "multiline", "firstColumn", "caretRow", "caretColumn", "selectionStart", "selectionEnd",
              "blackUnder", "rowHeight", "visibleLines", "lineCount"})
            m_model.Changed(name);
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, canvas, m_list);

        PortedSide ported(canvas, letterHeight);
        ported.dcFont = m_dcFont;
        Client::Tests::DrawTheOldEdit(ported.batch, ported.Context(), ported.drawer, portedEdit, field.focused);

        const auto drawn = Tests::VerticesOf(m_list, NamerOf(m_store));
        auto expected = Tests::VerticesOf(ported.batch, NamerOf(ported.store));
        if (field.bar)
        {
            ASSERT_GT(expected.size(), BarVertices);
            // What is dropped is the bar's art and its track, not a letter of the field.
            for (auto at = expected.end() - static_cast<std::ptrdiff_t>(BarVertices); at != expected.end(); ++at)
                EXPECT_NE(at->texture.rfind("text '", 0), 0u) << "a letter among the bar's quads";
            expected.resize(expected.size() - BarVertices);
        }
        EXPECT_FALSE(expected.empty());
        Tests::ExpectTheSameVertices(drawn, expected);
        Tests::ExpectNoWarning(m_sink);
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    // Whether the letters' height follows the screen (SizedLetters), as the game's fonts do.
    bool m_sizedFonts = false;
    // The document the window opens, its units and the DC's font the ported draw measures in.
    std::string m_document = "campo";
    GuiUnits m_units = GuiUnits::Reference;
    FontKind m_dcFont = FontKind::Normal;
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    Gui::FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    Core::PixelSize m_screen{};
    // Before the host, so they outlive it.
    Render::GuiDrawList m_list;
    GuiModel m_model{"campo"};
    EditView m_view;
    std::unique_ptr<GuiHost> m_host;
    WindowId m_window{};
};

struct ParityCase
{
    FieldCase field;
    Core::PixelSize screen;
};

void PrintTo(const ParityCase& parity, std::ostream* out)
{
    *out << parity.field.name << (parity.screen.width == Xga.width ? "At1024" : "At1920");
}

std::vector<ParityCase> EveryField()
{
    std::vector<ParityCase> cases;
    for (const FieldCase& field : Fields())
    {
        cases.push_back({field, Xga});
        cases.push_back({field, FullHd});
    }
    return cases;
}

class Season1EditParityTest : public Season1EditTest, public ::testing::WithParamInterface<ParityCase>
{
};

TEST_P(Season1EditParityTest, AnEditDrawsAsTheOldEdit)
{
    Open(GetParam().screen);
    ASSERT_FALSE(HasFatalFailure());

    ExpectTheSameQuads(GetParam().field);
}

INSTANTIATE_TEST_SUITE_P(Fields, Season1EditParityTest, ::testing::ValuesIn(EveryField()),
                         [](const ::testing::TestParamInfo<ParityCase>& parameter)
                         {
                             std::ostringstream name;
                             PrintTo(parameter.param, &name);
                             return name.str();
                         });

// The login's EDITs (front end Task 4): a window in GuiUnits::AreaPixels, the field's corner in area pixels that the
// game takes to the design, measured in the font the DC holds (measure-font), on the scene's grown canvas.
TEST_F(Season1EditTest, AnEditInAreaPixelsDrawsAsTheOldEditOnTheGrownScene)
{
    m_document = "campo-area";
    m_units = GuiUnits::AreaPixels;
    m_dcFont = FontKind::Bold;
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        const Core::PixelSize area = Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene).area;
        for (const FieldCase& field : {Fields()[1], Fields()[3]})
        {
            SCOPED_TRACE(field.name);
            const auto atTheDesign = [&field, area](Core::PixelSize at)
            {
                OldEdit edit = field.make(at);
                edit.base.x = Render::Text::DesignX(FieldX, area);
                edit.base.y = Render::Text::DesignY(FieldY, area);
                return edit;
            };
            OldEdit shownEdit = atTheDesign(screen);
            OldEdit portedEdit = atTheDesign(screen);
            ExpectTheSameQuads(field, shownEdit, portedEdit);
        }
        m_host.reset();
    }
}

// A field that draws nothing proves nothing: the scenarios that scroll or follow did.
TEST_F(Season1EditTest, TheScrolledFieldReallyScrolls)
{
    Open(Xga);
    ASSERT_FALSE(HasFatalFailure());
    const FieldCase scrolled = Fields()[4];
    OldEdit edit = scrolled.make(Xga);
    PortedSide side(Tests::HudOf(Xga));

    const EditView view = Ui::ViewOfTheEdit(edit, true, side.Context());

    EXPECT_EQ(view.firstColumn, 25);
}

TEST_F(Season1EditTest, AnEditFollowsTheInterfaceSize)
{
    const Tests::ScopedInterfaceScale scale(InterfacePercent);
    Open(FullHd);
    ASSERT_FALSE(HasFatalFailure());

    for (const FieldCase& field : Fields())
        ExpectTheSameQuads(field);
}

// A field measures the height of "Q" the first time it is drawn and keeps it (+0xac), and the rows that fit (+0xd0)
// when it is made: after a resize the game's fonts are taller, and the field keeps drawing as it did.
struct ResizedCase
{
    std::size_t field;
    Core::PixelSize later;
};

void PrintTo(const ResizedCase& resized, std::ostream* out)
{
    *out << Fields()[resized.field].name << "Then" << (resized.later.width == FullHd.width ? "At1920" : "At1600");
}

class Season1EditResizeTest : public Season1EditTest, public ::testing::WithParamInterface<ResizedCase>
{
};

TEST_P(Season1EditResizeTest, AFieldDrawnBeforeAResizeKeepsItsRowHeight)
{
    m_sizedFonts = true;
    Open(Xga);
    ASSERT_FALSE(HasFatalFailure());
    const FieldCase field = Fields()[GetParam().field];
    OldEdit shownEdit = field.make(Xga);
    OldEdit portedEdit = field.make(Xga);
    PortedSide before(Tests::HudOf(Xga), LetterHeightAt(Xga));
    static_cast<void>(Ui::ViewOfTheEdit(shownEdit, field.focused, before.Context()));
    PortedSide beforePorted(Tests::HudOf(Xga), LetterHeightAt(Xga));
    Client::Tests::DrawTheOldEdit(beforePorted.batch, beforePorted.Context(), beforePorted.drawer, portedEdit,
                                  field.focused);
    ASSERT_GT(shownEdit.caretHeight, 0.0f);

    m_host->Resize(GetParam().later);
    m_screen = GetParam().later;

    ExpectTheSameQuads(field, shownEdit, portedEdit);
    EXPECT_EQ(shownEdit.caretHeight, static_cast<float>(LetterHeightAt(Xga)));
}

INSTANTIATE_TEST_SUITE_P(Fields, Season1EditResizeTest,
                         ::testing::Values(ResizedCase{7, FullHd}, ResizedCase{7, Resized}, ResizedCase{8, FullHd},
                                           ResizedCase{9, Resized}, ResizedCase{11, FullHd}, ResizedCase{11, Resized}),
                         [](const ::testing::TestParamInfo<ResizedCase>& parameter)
                         {
                             std::ostringstream name;
                             PrintTo(parameter.param, &name);
                             return name.str();
                         });

TEST_F(Season1EditTest, AnEditFollowsAResize)
{
    Open(Xga);
    ASSERT_FALSE(HasFatalFailure());
    m_host->Resize(Resized);
    m_screen = Resized;

    for (const FieldCase& field : Fields())
        ExpectTheSameQuads(field);
}
} // namespace
} // namespace Client::Gui
