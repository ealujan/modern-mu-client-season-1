#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiModel.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/TextField.h"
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
// field, draws the quads OldDraw::DrawTheOldEdit draws for a copy of it, with the colors, the letters and the blends.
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
    edit.text.SetText(bytes);
    return edit;
}

// The letter body's shape: rows, three of them in view.
OldEdit RowsOf(std::string_view bytes, Core::PixelSize screen)
{
    OldEdit edit = FieldOf("");
    edit.text = TextField(1000, false, TextField::Charset::Latin1);
    edit.text.SetText(bytes);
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

// The ported side: a batch on the canvas, and the letters the game draws with, in CodedLetters.
struct PortedSide
{
    explicit PortedSide(const Render::CanvasTransform& canvas) : cache(letters, store), drawer(cache, batch, log)
    {
        batch.Begin(canvas.screen);
        batch.SetCanvas(canvas);
    }

    Ui::OldWindowDrawContext Context()
    {
        return Ui::OldWindowDrawContext{.sprites = batch, .text = drawer, .dcFont = dcFont, .textColors = colors};
    }

    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Tests::CodedLetters letters;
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
    void Open(Core::PixelSize screen)
    {
        m_screen = screen;
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .fonts = Tests::CodedLettersFor},
                                    screen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        BindTheView();
        const auto window = m_host->Open("campo", m_model);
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
    }

    // What the document gives a field after ViewOfTheEdit, and what the ported draw gives a copy of it.
    void ExpectTheSameQuads(const FieldCase& field)
    {
        const Render::CanvasTransform canvas = Tests::HudOf(m_screen);
        OldEdit shownEdit = field.make(m_screen);
        PortedSide viewSide(canvas);
        m_view = Ui::ViewOfTheEdit(shownEdit, field.focused, viewSide.Context());
        for (const char* name : {"text", "masked", "multiline", "firstColumn", "caretRow", "caretColumn",
                                 "selectionStart", "selectionEnd", "blackUnder"})
            m_model.Changed(name);
        m_list.ClearCommands();
        m_host->Update();
        m_host->Render(m_window, canvas, m_list);

        OldEdit portedEdit = field.make(m_screen);
        PortedSide ported(canvas);
        Ui::OldDraw::DrawTheOldEdit(ported.Context(), portedEdit, field.focused);

        const auto drawn = Tests::VerticesOf(m_list, NamerOf(m_store));
        auto expected = Tests::VerticesOf(ported.batch, NamerOf(ported.store));
        if (field.bar)
        {
            ASSERT_GT(expected.size(), BarVertices);
            expected.resize(expected.size() - BarVertices);
        }
        EXPECT_FALSE(expected.empty());
        Tests::ExpectTheSameVertices(drawn, expected);
        Tests::ExpectNoWarning(m_sink);
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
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

// A field that draws nothing proves nothing: the scenarios that scroll or follow did.
TEST_F(Season1EditTest, TheScrolledFieldReallyScrolls)
{
    Open(Xga);
    ASSERT_FALSE(HasFatalFailure());
    const FieldCase scrolled = Fields()[4];
    OldEdit edit = scrolled.make(Xga);
    PortedSide side(Tests::HudOf(Xga));

    const EditView view = Ui::ViewOfTheEdit(edit, true, side.Context());

    EXPECT_GT(view.firstColumn, 0);
}

TEST_F(Season1EditTest, AnEditFollowsTheInterfaceSize)
{
    const Tests::ScopedInterfaceScale scale(InterfacePercent);
    Open(FullHd);
    ASSERT_FALSE(HasFatalFailure());

    for (const std::size_t field : {1u, 3u, 7u})
        ExpectTheSameQuads(Fields()[field]);
}

TEST_F(Season1EditTest, AnEditFollowsAResize)
{
    Open(Xga);
    ASSERT_FALSE(HasFatalFailure());
    m_host->Resize(Resized);
    m_screen = Resized;

    for (const std::size_t field : {1u, 3u, 7u})
        ExpectTheSameQuads(Fields()[field]);
}
} // namespace
} // namespace Client::Gui
