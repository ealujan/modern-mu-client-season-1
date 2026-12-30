#include "Chat/ChatViews.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Data/Textures/Texture.h"
#include "Gui/ChatWindows.h"
#include "Gui/OldWindowDocuments.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatInput.h"
#include "Ui/EditView.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "Ui/TextField.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/BarArt.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the player types in the example skin: the letters are the skin's, and the caret and the selection are where
// they are and not where the game's would be. The game's own letters have the height that they have in the screen, and
// a width that no letter of the skin has.
namespace Client::GameGui
{
namespace
{
using Ui::EditView;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 6> Screens{
    {FullHdScreen, {640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {2560, 1440}}};
constexpr std::array<int, 3> Percents{100, 75, 150};
// In pixels, how far a letter or a caret may be from its place: that falls on a whole one, and a j begins before it.
constexpr float Rounding = 1.5f;
// Between a field's edges and what it shows, in units.
constexpr float Margin = 2.0f;
constexpr std::string_view Accents = "Ação, señor: ¿vamos à maçã com você?";

int GameRowsOn(const Render::ScreenLayout& layout)
{
    return Render::Text::FontHeightFor(Render::Text::FontKind::Normal, layout);
}

Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
GameLettersOf(const Render::ScreenLayout& layout)
{
    const int rows = GameRowsOn(layout);
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(
        std::make_unique<Tests::FakeGlyphRasterizer>(rows / 2, rows));
}

Box BoxOf(const Ui::Rect& rect)
{
    const auto left = static_cast<float>(rect.x);
    const auto top = static_cast<float>(rect.y);
    return {left, top, left + static_cast<float>(rect.width), top + static_cast<float>(rect.height)};
}

// An old window's field.
constexpr std::int32_t FieldWidth = 120;
constexpr std::int32_t FieldHeight = 14;

// A field with the caret after `caret` characters of `text`; without one, the caret's off half.
EditView Typed(std::string_view text, std::optional<int> caret = std::nullopt)
{
    EditView view;
    view.text = text;
    view.caretColumn = caret.value_or(-1);
    view.caretPlace = caret.value_or(0);
    return view;
}

// The same field in the caret's off half.
EditView Unlit(EditView view)
{
    view.caretColumn = -1;
    return view;
}

// A single-line EDIT with the focus, as the game's windows have it: its text, its caret and its first column in view,
// in the game's letters.
class GameField
{
public:
    GameField(std::string_view bytes, Core::PixelSize screen)
        : m_screen(Tests::HudOf(screen).area), m_letters(GameLettersOf(Render::ScreenLayout::For(screen)).Value())
    {
        constexpr std::int32_t MostLetters = 100;
        edit.base.width = FieldWidth;
        edit.base.height = FieldHeight;
        edit.text = Ui::TextField(MostLetters, false, Ui::TextField::Charset::Windows1252Xp);
        edit.text.SetText(bytes);
    }

    // What this draw shows, with the caret lit or in its off half.
    [[nodiscard]] EditView View(bool lit)
    {
        constexpr int FirstUnlitDraw = 12;
        edit.draws = lit ? 0 : FirstUnlitDraw;
        return Ui::ViewOfTheEdit(edit, true,
                                 {.screen = m_screen, .measure = *m_letters, .dcFont = m_font, .textColors = m_colors});
    }

    Ui::OldEdit edit;

private:
    Core::PixelSize m_screen;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_letters;
    Render::Text::FontKind m_font = Render::Text::FontKind::Normal;
    Render::Text::TextColors m_colors{};
};

// What a field drew: its letters, a piece a row, its caret and the bands of its selection.
struct DrawnField
{
    std::vector<DrawnPiece> letters;
    std::vector<Box> carets;
    std::vector<Box> bands;
    bool inTheGamesLetters = false;

    [[nodiscard]] std::size_t Glyphs() const
    {
        std::size_t glyphs = 0;
        for (const DrawnPiece& piece : letters)
            glyphs += piece.glyphs;
        return glyphs;
    }
};

// The skin's single-line fields, but for the guild's name, which is short.
enum class Field : std::uint8_t
{
    Message,
    Whisper,
    Talk,
    Receiver,
    Subject,
    Friend,
};
constexpr std::array<std::pair<Field, std::string_view>, 6> SingleLines{{{Field::Message, "message"},
                                                                         {Field::Whisper, "whisper"},
                                                                         {Field::Talk, "talk"},
                                                                         {Field::Receiver, "receiver"},
                                                                         {Field::Subject, "subject"},
                                                                         {Field::Friend, "friend"}}};

class FieldsOnScreen
{
public:
    explicit FieldsOnScreen(Core::PixelSize screen)
        : m_documents(screen, GameLettersOf, nullptr, std::string(Example)), m_hud(Tests::HudOf(screen)),
          m_chat(m_documents.OpenWindows<ChatWindows>()), m_windows(m_documents.OpenWindows<OldWindowDocuments>())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_chat != nullptr && m_windows != nullptr;
    }

    // One pixel of the screen, in reference units.
    [[nodiscard]] float Pixels(float count) const
    {
        return 2.0f * count * HalfAPixelOn(m_hud);
    }

    // The chat's message field.
    [[nodiscard]] DrawnField Message(const EditView& message)
    {
        Chat::ChatViews views;
        views.input.boxShown = true;
        views.input.fieldsShown = true;
        views.input.message = message;
        m_chat->Show(Chat::ChatLayer::Input, views, m_hud);
        m_documents.list.ClearCommands();
        m_chat->Draw(Chat::ChatLayer::Input, m_hud, m_documents.list);
        return Read(BoxOf(Ui::ChatMessageBox));
    }

    // The window of `field`, which shows `edit`.
    [[nodiscard]] DrawnWindow WindowOf(Field field, const EditView& edit)
    {
        Chat::ChatViews chat;
        Ui::ChatWindowView talk;
        Ui::LetterWriteView letter;
        Ui::AddFriendBoxView box;
        Ui::OldEdit place;
        place.base.x = 60;
        place.base.y = 90;
        place.base.width = FieldWidth;
        place.base.height = FieldHeight;
        const Ui::EditFieldView old{.shown = true, .focused = true, .edit = edit, .bar = std::nullopt, .field = &place};
        switch (field)
        {
        case Field::Message:
            chat.input.message = edit;
            return ChatWindowOf(chat);
        case Field::Whisper:
            chat.input.whisper = edit;
            return ChatWindowOf(chat);
        case Field::Talk:
            talk.field = old;
            return OldWindowOf(Ui::OldWindowKind::ChatWindow, talk);
        case Field::Receiver:
            letter.to = old;
            return OldWindowOf(Ui::OldWindowKind::LetterWriteWindow, letter);
        case Field::Subject:
            letter.subject = old;
            return OldWindowOf(Ui::OldWindowKind::LetterWriteWindow, letter);
        case Field::Friend:
            box.field = old;
            return OldWindowOf(Ui::OldWindowKind::AddFriendBox, box);
        }
        return {};
    }

    // Where the text of `field` starts, seen or not.
    [[nodiscard]] float StartOf(Field field, const EditView& edit)
    {
        const DrawnWindow drawn = WindowOf(field, edit);
        const auto letters = std::ranges::max_element(drawn.texts, {}, &DrawnPiece::glyphs);
        EXPECT_NE(letters, drawn.texts.end());
        return letters != drawn.texts.end() ? letters->box.left : 0.0f;
    }

    void Resize(Core::PixelSize screen)
    {
        m_documents.host->Resize(screen);
        m_documents.screenOf = screen;
        m_hud = Tests::HudOf(screen);
    }

    // The body of a letter being written, `edit`, whose rows `body` has.
    [[nodiscard]] DrawnField Body(const Ui::OldEdit& edit, const EditView& body)
    {
        constexpr std::int32_t BarWidth = 15;
        Ui::LetterWriteView letter;
        letter.body =
            Ui::EditFieldView{.shown = true, .focused = true, .edit = body, .bar = Ui::EditBarView{}, .field = &edit};
        const Ui::OldWindowView view{
            .kind = Ui::OldWindowKind::LetterWriteWindow, .frame = {}, .content = std::move(letter)};
        m_windows->Show(view, m_hud);
        m_documents.list.ClearCommands();
        m_windows->Draw(view.kind, m_hud, m_documents.list);
        const Ui::OldWindowBase& base = edit.base;
        return Read(BoxOf(Ui::Rect{base.x, base.y, base.width - BarWidth, base.height}));
    }

    [[nodiscard]] std::vector<Render::GuiMeshId> Meshes() const
    {
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : m_documents.list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    }

private:
    [[nodiscard]] DrawnWindow ChatWindowOf(Chat::ChatViews& views)
    {
        views.input.boxShown = true;
        views.input.fieldsShown = true;
        m_chat->Show(Chat::ChatLayer::Input, views, m_hud);
        m_documents.list.ClearCommands();
        m_chat->Draw(Chat::ChatLayer::Input, m_hud, m_documents.list);
        return ReadTheList(m_documents, m_hud, {}, m_art);
    }

    [[nodiscard]] DrawnWindow OldWindowOf(Ui::OldWindowKind kind, Ui::OldWindowContent content)
    {
        const Ui::OldWindowView view{.kind = kind, .frame = {}, .content = std::move(content)};
        m_windows->Show(view, m_hud);
        m_documents.list.ClearCommands();
        m_windows->Draw(kind, m_hud, m_documents.list);
        return ReadTheList(m_documents, m_hud, {}, m_art);
    }

    // What the documents' list has around `field`.
    [[nodiscard]] DrawnField Read(const Box& field)
    {
        constexpr float Opaque = 0.9f;
        const DrawnWindow drawn = ReadTheList(m_documents, m_hud, {}, m_art);
        DrawnField shown;
        for (const DrawnPiece& text : drawn.texts)
        {
            if (!Overlap(text.box, field))
                continue;
            shown.letters.push_back(text);
            shown.inTheGamesLetters = shown.inTheGamesLetters || Tests::IsGuiText(*text.texture);
        }
        for (const DrawnPiece& flat : drawn.flats)
        {
            if (IsInside(flat.seen, field, 1.0f))
                (flat.color.a > Opaque ? shown.carets : shown.bands).push_back(flat.box);
        }
        return shown;
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Tests::SkinDocuments m_documents;
    Render::CanvasTransform m_hud;
    std::unique_ptr<ChatWindows> m_chat;
    std::unique_ptr<OldWindowDocuments> m_windows;
};

// How many letters a text of the game's has: a byte each, the spaces too.
std::size_t LettersOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or("").size();
}

TEST(ExampleFieldsTest, WhatIsTypedIsInTheSkinsLetters)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        for (const std::string_view text :
             {std::string_view("Vamos a la Torre Perdida?"), Accents, std::string_view("********")})
        {
            const DrawnField drawn = fields.Message(Typed(text));
            EXPECT_FALSE(drawn.inTheGamesLetters);
            EXPECT_EQ(drawn.Glyphs(), LettersOf(text)) << text;
            EXPECT_TRUE(drawn.carets.empty());
            EXPECT_TRUE(drawn.bands.empty());
        }
    }
}

// The caret after some letters is where a text of those letters ends, and a band goes from one place to another.
TEST(ExampleFieldsTest, TheCaretAndTheSelectionAreMeasuredInTheSkinsLetters)
{
    constexpr std::string_view Text = "MiMiçãoWñi";
    constexpr int Length = 10;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        const std::string bytes = Core::EncodeWindows1252Xp(Text).value_or("");
        ASSERT_EQ(bytes.size(), static_cast<std::size_t>(Length));
        std::vector<float> places;
        for (int caret = 0; caret <= Length; ++caret)
        {
            const DrawnField drawn = fields.Message(Typed(Text, caret));
            ASSERT_EQ(drawn.carets.size(), 1u);
            places.push_back(drawn.carets.front().left);
            if (caret == 0)
                continue;
            const std::string before = Core::DecodeWindows1252(bytes.substr(0, static_cast<std::size_t>(caret)));
            const DrawnField alone = fields.Message(Typed(before));
            ASSERT_EQ(alone.letters.size(), 1u);
            EXPECT_NEAR(places.back(), alone.letters.front().box.right, fields.Pixels(2.5f)) << before;
        }
        EXPECT_TRUE(std::ranges::is_sorted(places, std::ranges::less_equal{}));

        EditView chosen = Typed(Text, 7);
        chosen.selectionStart = 2;
        chosen.selectionEnd = 7;
        const DrawnField drawn = fields.Message(chosen);
        ASSERT_EQ(drawn.bands.size(), 1u);
        EXPECT_NEAR(drawn.bands.front().left, places[2], fields.Pixels(0.1f));
        EXPECT_NEAR(drawn.bands.front().right, places[7], fields.Pixels(0.1f));
    }
}

// A text longer than its field, from whatever column the game shows it: the caret is always inside, and so is every
// letter that is seen. The caret's off half moves nothing.
TEST(ExampleFieldsTest, ALongTextRunsSoThatTheCaretIsInSight)
{
    constexpr int Length = 60;
    Box field = BoxOf(Ui::ChatMessageBox);
    field.left += Margin;
    field.right -= Margin;
    for (const char letter : {'W', 'i'})
    {
        const std::string text(static_cast<std::size_t>(letter == 'W' ? Length : 4 * Length), letter);
        const auto length = static_cast<int>(text.size());
        for (const Core::PixelSize screen : Screens)
        {
            SCOPED_TRACE(std::format("{} {}", letter, screen.width));
            FieldsOnScreen fields(screen);
            ASSERT_TRUE(fields.Opened());
            for (const int caret : {length, length - 1, length / 2, length / 2 + 3, 0, 1, length / 3, length})
            {
                for (const int first : {0, caret / 2, caret})
                {
                    SCOPED_TRACE(std::format("{} from {}", caret, first));
                    EditView view = Typed(text, caret);
                    view.firstColumn = first;
                    const DrawnField drawn = fields.Message(view);
                    ASSERT_EQ(drawn.carets.size(), 1u);
                    EXPECT_TRUE(IsInside(drawn.carets.front(),
                                         {field.left, field.top - 1.0f, field.right, field.bottom},
                                         fields.Pixels(Rounding)))
                        << ::testing::PrintToString(drawn.carets.front());
                    ASSERT_EQ(drawn.letters.size(), 1u);
                    const DrawnPiece& letters = drawn.letters.front();
                    EXPECT_GE(letters.seen.left, field.left - fields.Pixels(3.5f));
                    EXPECT_LE(letters.seen.right, field.right + fields.Pixels(Rounding));
                    // No room is left at an end while there is text beyond the other.
                    EXPECT_LE(letters.seen.left, field.left + fields.Pixels(3.0f));
                    EXPECT_GE(letters.seen.right, field.right - fields.Pixels(5.0f));
                    const DrawnField off = fields.Message(Unlit(view));
                    ASSERT_EQ(off.letters.size(), 1u);
                    EXPECT_EQ(off.letters.front().box.left, letters.box.left);
                }
            }
            // A text that is short again starts at the field's left.
            const DrawnField drawn = fields.Message(Typed("Wi", 2));
            ASSERT_EQ(drawn.letters.size(), 1u);
            EXPECT_NEAR(drawn.letters.front().box.left, field.left, fields.Pixels(3.0f));
        }
    }
}

// The windows of a kind share one document: with two friends' chats open, or two letters being written, the text of the
// one that is typed in stays where it is while its caret blinks, wherever that is.
TEST(ExampleFieldsTest, AnotherWindowOfTheDocumentMovesNoText)
{
    constexpr std::size_t Length = 60;
    for (const Core::PixelSize screen : Screens)
    {
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        for (const auto& [field, name] : SingleLines)
        {
            for (const std::size_t caret : {Length, Length / 2, std::size_t{0}})
            {
                SCOPED_TRACE(std::format("{} {} {}", name, screen.width, caret));
                GameField typed(std::string(Length, 'W'), screen);
                typed.edit.text.SetCursor(caret);
                static_cast<void>(fields.WindowOf(field, Typed("hola")));
                const float lit = fields.StartOf(field, typed.View(true));
                static_cast<void>(fields.WindowOf(field, Typed("hola")));
                EXPECT_EQ(fields.StartOf(field, typed.View(false)), lit);
            }
        }
    }
}

// Home, End and Delete do not light the caret: the text goes at once where it is with the caret lit.
TEST(ExampleFieldsTest, HomeEndAndDeleteShowTheirPlaceInTheOffHalf)
{
    constexpr std::size_t Length = 60;
    constexpr std::size_t Deleted = 25;
    using Step = void (*)(Ui::TextField&);
    constexpr std::array<std::pair<Step, std::string_view>, 5> Steps{
        {{[](Ui::TextField& text) { text.MoveEnd(); }, "End"},
         {[](Ui::TextField& text) { text.MoveHome(); }, "Home"},
         {[](Ui::TextField& text) { text.MoveEnd(); }, "End again"},
         {[](Ui::TextField& text) { text.SetCursor(Length / 2); }, "the middle"},
         {[](Ui::TextField& text)
          {
              for (std::size_t letter = 0; letter < Deleted; ++letter)
                  text.Delete();
          },
          "Delete"}}};
    FieldsOnScreen fields(FullHdScreen);
    ASSERT_TRUE(fields.Opened());
    GameField typed(std::string(Length, 'W'), FullHdScreen);
    std::vector<float> starts;
    for (const auto& [step, name] : Steps)
    {
        SCOPED_TRACE(name);
        step(typed.edit.text);
        const float unlit = fields.StartOf(Field::Talk, typed.View(false));
        EXPECT_EQ(unlit, fields.StartOf(Field::Talk, typed.View(true)));
        starts.push_back(unlit);
    }
    EXPECT_LT(starts[0], starts[1]);
    EXPECT_EQ(starts[2], starts[0]);
    EXPECT_GT(starts[3], starts[0]);
}

// Where the chat's text starts with the caret after its last letter and in its middle, lit or in the off half.
std::vector<float> StartsOnScreen(FieldsOnScreen& fields, Core::PixelSize screen, bool lit)
{
    constexpr std::size_t Length = 60;
    std::vector<float> starts;
    for (const std::size_t caret : {Length, Length / 2})
    {
        GameField typed(std::string(Length, 'W'), screen);
        typed.edit.text.SetCursor(caret);
        starts.push_back(fields.StartOf(Field::Message, typed.View(lit)));
    }
    return starts;
}

// A text that has run is at the same place after a resize, or a change of the interface's size, as in a client that
// opened with them, the caret lit or not.
TEST(ExampleFieldsTest, ATextThatRanFollowsTheScreensSize)
{
    constexpr std::array<std::pair<Core::PixelSize, int>, 6> ScreensAndPercents{{{FullHdScreen, 100},
                                                                                 {{800, 600}, 100},
                                                                                 {{2560, 1440}, 100},
                                                                                 {FullHdScreen, 75},
                                                                                 {FullHdScreen, 150},
                                                                                 {FullHdScreen, 100}}};
    std::vector<std::vector<float>> asOpened;
    for (const auto& [screen, percent] : ScreensAndPercents)
    {
        const Tests::ScopedInterfaceScale scale(percent);
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        asOpened.push_back(StartsOnScreen(fields, screen, true));
    }
    FieldsOnScreen fields(FullHdScreen);
    ASSERT_TRUE(fields.Opened());
    for (std::size_t at = 0; at < ScreensAndPercents.size(); ++at)
    {
        const auto& [screen, percent] = ScreensAndPercents.at(at);
        SCOPED_TRACE(std::format("{} at {}", screen.width, percent));
        const Tests::ScopedInterfaceScale scale(percent);
        fields.Resize(screen);
        EXPECT_EQ(StartsOnScreen(fields, screen, false), asOpened[at]);
        EXPECT_EQ(StartsOnScreen(fields, screen, true), asOpened[at]);
    }
}

// Each field's text stays inside the well that the skin draws around it, with some room before its edges.
TEST(ExampleFieldsTest, ALongTextAndItsCaretEndInsideTheirWell)
{
    constexpr int Length = 60;
    constexpr float Room = 1.5f;
    constexpr float RoomAtTheStart = 3.0f;
    constexpr float CaretsRed = 0xf0 / 255.0f;
    constexpr float CaretsGreen = 0xd3 / 255.0f;
    const std::string text(static_cast<std::size_t>(Length), 'W');
    for (const Core::PixelSize screen : Screens)
    {
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        for (const auto& [field, name] : SingleLines)
        {
            SCOPED_TRACE(std::format("{} {}", name, screen.width));
            EditView typed = Typed(text, Length);
            typed.rowHeight = GameRowsOn(Render::ScreenLayout::For(screen));
            const DrawnWindow drawn = fields.WindowOf(field, typed);
            const auto letters = std::ranges::max_element(drawn.texts, {}, &DrawnPiece::glyphs);
            ASSERT_NE(letters, drawn.texts.end());
            const auto caret = std::ranges::find_if(
                drawn.flats, [](const DrawnPiece& flat)
                { return std::abs(flat.color.r - CaretsRed) < 0.01f && std::abs(flat.color.g - CaretsGreen) < 0.01f; });
            ASSERT_NE(caret, drawn.flats.end());
            // The well is the smallest art under the text's start.
            const Box start{letters->seen.left, MiddleOf(letters->seen).y, letters->seen.left + 1.0f,
                            MiddleOf(letters->seen).y + 1.0f};
            const DrawnPiece* well = nullptr;
            for (const DrawnPiece& art : drawn.art)
            {
                if (IsInside(start, art.box, 0.0f) && (well == nullptr || art.box.Width() < well->box.Width()))
                    well = &art;
            }
            ASSERT_NE(well, nullptr);
            EXPECT_GE(letters->seen.left, well->box.left + RoomAtTheStart);
            EXPECT_LE(letters->seen.right, well->box.right - Room);
            EXPECT_LE(caret->box.right, well->box.right - Room);
            EXPECT_GE(caret->box.top, well->box.top);
            EXPECT_LE(caret->box.bottom, well->box.bottom);
        }
    }
}

TEST(ExampleFieldsTest, AFieldThatShowsTheSameIsNotMadeAgain)
{
    FieldsOnScreen fields(FullHdScreen);
    ASSERT_TRUE(fields.Opened());
    EditView view = Typed(Accents, 4);
    view.selectionEnd = 4;
    static_cast<void>(fields.Message(view));
    const std::vector<Render::GuiMeshId> first = fields.Meshes();
    static_cast<void>(fields.Message(view));
    EXPECT_EQ(fields.Meshes(), first);
}

// The body of a letter being written as its window makes it, with `bytes` in it.
Ui::OldEdit BodyWith(std::string_view bytes, Core::PixelSize screen, const Render::Text::ITextMeasure& letters)
{
    constexpr std::int32_t MostLetters = 1000;
    Ui::OldEdit edit;
    edit.base.id = 7;
    edit.base.x = 105;
    edit.base.y = 113;
    edit.base.width = 0xee;
    edit.base.height = 0x87;
    edit.text = Ui::TextField(MostLetters, false, Ui::TextField::Charset::Windows1252Xp);
    edit.text.SetText(bytes);
    // On the area of the Hud's canvas, as the game makes it.
    Ui::MakeTheEditMultiline(edit, letters, Render::Text::FontKind::Normal, Tests::HudOf(screen).area);
    return edit;
}

// Its rows in view, as the game wraps them in its letters.
EditView RowsInViewOf(const Ui::OldEdit& edit, const Render::Text::ITextMeasure& letters, int rowHeight)
{
    EditView view;
    view.multiline = true;
    view.rowHeight = rowHeight;
    const std::vector<std::string_view> rows = Ui::EditLines(edit, letters);
    const std::size_t shown = std::min(rows.size(), static_cast<std::size_t>(edit.visibleLines));
    for (std::size_t row = 0; row < shown; ++row)
        view.text += (row == 0 ? "" : "\n") + Core::DecodeWindows1252(rows[row]);
    return view;
}

// The rows are the game's, wrapped in its letters. In the skin's none is cut, leaves the box or touches another, with
// the widest letters and with the tallest, on every screen and at every size of the interface.
TEST(ExampleFieldsTest, ALettersRowsAreWholeInTheirBoxAndApart)
{
    constexpr std::string_view Tallest = "\xc1\xc9\xd1\xd5\xc7gjpqy";
    for (const int percent : Percents)
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : Screens)
        {
            SCOPED_TRACE(std::format("{} x {} at {}", screen.width, screen.height, percent));
            FieldsOnScreen fields(screen);
            ASSERT_TRUE(fields.Opened());
            const int rowHeight = GameRowsOn(Render::ScreenLayout::For(screen));
            const Tests::FakeGlyphRasterizer game(rowHeight / 2, rowHeight);
            std::string tall;
            for (int times = 0; times < 60; ++times)
                tall += Tallest;
            for (const std::string& text : {std::string(900, 'W'), tall})
            {
                const Ui::OldEdit edit = BodyWith(text, screen, game);
                const EditView view = RowsInViewOf(edit, game, rowHeight);
                const DrawnField drawn = fields.Body(edit, view);
                const auto rows = static_cast<std::size_t>(std::ranges::count(view.text, '\n')) + 1;
                ASSERT_GT(rows, 3u);
                ASSERT_EQ(drawn.letters.size(), rows);
                EXPECT_FALSE(drawn.inTheGamesLetters);
                EXPECT_EQ(drawn.Glyphs(), LettersOf(view.text) - (rows - 1));
                const float left = static_cast<float>(edit.base.x) + Margin;
                const auto top = static_cast<float>(edit.base.y);
                const float height = fields.Pixels(static_cast<float>(rowHeight));
                for (std::size_t row = 0; row < rows; ++row)
                {
                    const float rowTop = top + static_cast<float>(row) * height;
                    const Box place{left, rowTop, left + static_cast<float>(edit.base.width) - 15.0f - 2.0f * Margin,
                                    rowTop + height};
                    EXPECT_TRUE(IsInside(drawn.letters[row].box, place, fields.Pixels(Rounding)))
                        << row << ": " << ::testing::PrintToString(drawn.letters[row].box) << " in "
                        << ::testing::PrintToString(place);
                    EXPECT_TRUE(IsInside(drawn.letters[row].box, drawn.letters[row].seen, 0.0f));
                }
                EXPECT_LE(top + static_cast<float>(rows) * height,
                          top + static_cast<float>(edit.base.height) + fields.Pixels(Rounding));
            }
        }
    }
}

// The caret is in its row, and a selection has a band in each row that it crosses.
TEST(ExampleFieldsTest, ALettersCaretAndSelectionAreInTheirRows)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        FieldsOnScreen fields(screen);
        ASSERT_TRUE(fields.Opened());
        const int rowHeight = GameRowsOn(Render::ScreenLayout::For(screen));
        const Tests::FakeGlyphRasterizer game(rowHeight / 2, rowHeight);
        const Ui::OldEdit edit = BodyWith("ma\xf1"
                                          "ana\r\nen Devias\r\n\r\nal sur",
                                          screen, game);
        EditView view = RowsInViewOf(edit, game, rowHeight);
        view.caretRow = 1;
        view.caretColumn = 2;
        // From the second letter of the first row to the first of the last.
        view.selectionStart = 1;
        view.selectionEnd = 19;
        const DrawnField drawn = fields.Body(edit, view);

        const auto top = static_cast<float>(edit.base.y);
        const float height = fields.Pixels(static_cast<float>(rowHeight));
        ASSERT_EQ(drawn.carets.size(), 1u);
        EXPECT_NEAR(drawn.carets.front().top, top + height, fields.Pixels(Rounding));
        EXPECT_NEAR(drawn.carets.front().bottom, top + 2.0f * height, fields.Pixels(Rounding));
        ASSERT_EQ(drawn.letters.size(), 3u);
        // The selection's bands are one mesh, from the first row's to the last's.
        ASSERT_EQ(drawn.bands.size(), 1u);
        EXPECT_NEAR(drawn.bands.front().top, top, fields.Pixels(Rounding));
        EXPECT_NEAR(drawn.bands.front().bottom, top + 4.0f * height, fields.Pixels(Rounding));
        EXPECT_NEAR(drawn.bands.front().right, drawn.letters[1].box.right, fields.Pixels(2.5f));
    }
}

// The elements of `rml` that draw a text in the game's letters or in its digits: <mu-edit> does without `letters`.
std::vector<std::string> InTheGamesLetters(std::string_view rml)
{
    constexpr std::array<std::string_view, 4> Always{"mu-text", "mu-labels", "mu-number", "mu-help"};
    constexpr std::string_view Start = "<mu-";
    std::vector<std::string> found;
    for (std::size_t at = rml.find(Start); at != std::string_view::npos; at = rml.find(Start, at + 1))
    {
        // A '>' between quotes is of a condition.
        bool quoted = false;
        std::size_t end = at;
        while (end < rml.size() && (quoted || rml[end] != '>'))
            quoted = quoted != (rml[end++] == '"');
        const std::string_view element = rml.substr(at + 1, end - at - 1);
        const std::string_view tag = element.substr(0, element.find_first_of(" \r\n/"));
        if (std::ranges::find(Always, tag) != Always.end() ||
            (tag == "mu-edit" && element.find(" letters=\"") == std::string_view::npos))
            found.emplace_back(element);
    }
    return found;
}

TEST(ExampleFieldsTest, NoDocumentDrawsATextInTheGamesLetters)
{
    std::size_t documents = 0;
    for (const auto& file : std::filesystem::directory_iterator(ExampleRoot()))
    {
        if (file.path().extension() != ".rml")
            continue;
        ++documents;
        for (const std::string& element : InTheGamesLetters(FileText(file.path())))
            ADD_FAILURE() << file.path().filename() << " draws in the game's letters: <" << element << ">";
    }
    EXPECT_GT(documents, 0u);
    // season1's do: its fields, its texts and its numbers.
    const std::filesystem::path season1 = InterfaceRoot() / "skins" / "season1";
    for (const std::string_view document : {"chat-entrada.rml", "guerra.rml", "nombres.rml", "barra-frente.rml"})
        EXPECT_FALSE(InTheGamesLetters(FileText(season1 / document)).empty()) << document;
}
} // namespace
} // namespace Client::GameGui
