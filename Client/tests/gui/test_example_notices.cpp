#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiHost.h"
#include "Gui/HeroNoticeWindows.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/MapBannerView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/CursorDocuments.h"
#include "support/DamageDocuments.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/HudNoticeDocuments.h"
#include "support/SkinDocuments.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the example skin shows over the world: the hero's status icons and warnings, the macro's bar, the name of the
// map one comes into and the damage numbers. The game places them and says of what kind they are.
namespace Client::GameGui
{
namespace
{
using Hud::HeroNoticeLayer;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, FullHdScreen}};
// The world's right edge, where the warnings' rows end, and the place the game keeps between that edge and the helper.
constexpr int WorldRight = 640;
constexpr int BeforeTheEdge = 15;
constexpr int RowHeight = 12;

Hud::HeroNoticesView EightStatuses()
{
    constexpr std::array<const char*, 4> Atlases{Hud::SkillAtlas, Hud::Skill2Atlas, Hud::CommandAtlas,
                                                 Hud::StatusAtlas};
    Hud::HeroNoticesView view;
    for (int slot = 0; slot < 8; ++slot)
        view.icons.push_back(
            {.left = 180 + slot * 25, .atlas = Atlases[static_cast<std::size_t>(slot) % 4], .cell = slot});
    return view;
}

// The warnings as the game places them together: the arrows, the helper under them and the worn pieces under it.
Hud::HeroNoticesView EveryWarning(std::string_view longer = {})
{
    const auto text = [longer](std::string_view of) { return std::string(of) + std::string(longer); };
    const Hud::PetGaugeView helper{.shown = true,
                                   .end = WorldRight - BeforeTheEdge,
                                   .top = 24,
                                   .text = text("Dinorant"),
                                   .gaugeLeft = 575.0f,
                                   .gaugeTop = 36.0f,
                                   .fill = 50};
    Hud::HeroNoticesView view;
    view.ammo.push_back({.left = 575, .top = 4, .text = text("Flechas 120 (3)")});
    view.helper = helper;
    view.durability = {.shown = true,
                       .left = WorldRight,
                       .rows = {{.top = 47, .text = text("Espada Curta (9/20)"), .kind = Hud::WornWarning},
                                {.top = 59, .text = text("Armadura de Couro (5/20)"), .kind = Hud::VeryWornWarning},
                                {.top = 71, .text = text("Calças de Couro (2/20)"), .kind = Hud::NearlyBrokenWarning},
                                {.top = 83, .text = text("Luvas de Couro (0/20)"), .kind = Hud::BrokenWarning}}};
    return view;
}

Hud::HeroNoticesView AMacroAt(int fill)
{
    Hud::HeroNoticesView view;
    view.macro = {.shown = true, .left = 293.0f, .fill = fill, .colours = {}};
    return view;
}

class ExampleNoticesTest : public ::testing::Test
{
protected:
    [[nodiscard]] DrawnWindow Draw(Tests::HudNoticeDocuments& notices, HeroNoticeLayer layer,
                                   const Hud::HeroNoticesView& view) const
    {
        const Render::CanvasTransform on = Tests::HudOf(notices.documents.screenOf);
        notices.windows->Show(layer, view, on);
        notices.documents.list.ClearCommands();
        notices.windows->Draw(layer, on, notices.documents.list);
        return ReadTheList(notices.documents, on, {}, m_art);
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

// The texts of a row are its shadow and itself: the last one.
const DrawnPiece* TextOfTheRowAt(const DrawnWindow& drawn, int top)
{
    const DrawnPiece* text = nullptr;
    for (const DrawnPiece& piece : drawn.texts)
    {
        const float middle = MiddleOf(piece.box).y;
        if (middle > static_cast<float>(top) && middle < static_cast<float>(top + RowHeight))
            text = &piece;
    }
    return text;
}

TEST_F(ExampleNoticesTest, EachDocumentIsTheExamplesWithTheGamesStatusIconsAlone)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Tests::HudNoticeDocuments notices(screen, nullptr, std::string(Example));
        ASSERT_TRUE(notices.Opened());
        EXPECT_FALSE(Draw(notices, HeroNoticeLayer::Icons, EightStatuses()).flats.empty());
        EXPECT_FALSE(Draw(notices, HeroNoticeLayer::Warnings, EveryWarning()).texts.empty());
        EXPECT_FALSE(Draw(notices, HeroNoticeLayer::Macro, AMacroAt(25)).texts.empty());
        for (const HeroNoticeLayer layer : {HeroNoticeLayer::Icons, HeroNoticeLayer::Warnings, HeroNoticeLayer::Macro})
        {
            const DrawnWindow idle = Draw(notices, layer, {});
            EXPECT_TRUE(idle.texts.empty() && idle.art.empty() && idle.flats.empty());
        }

        for (const Gui::GuiWindowFiles& window : notices.documents.host->OpenFiles())
        {
            EXPECT_FALSE(window.fellBack);
            EXPECT_TRUE(std::ranges::all_of(window.skinFiles, [](const std::string& file)
                                            { return file.starts_with("skins/ejemplo/"); }));
        }
        Tests::ExpectNoWarning(notices.documents.sink);
    }
}

// The game asks the mouse over the zone; the frame is a unit around it and leaves the next one alone.
TEST_F(ExampleNoticesTest, AStatusIconIsInTheGamesPlaceInsideItsFrame)
{
    const Hud::HeroNoticesView view = EightStatuses();
    for (const Core::PixelSize screen : Screens)
    {
        Tests::HudNoticeDocuments notices(screen, nullptr, std::string(Example));
        ASSERT_TRUE(notices.Opened());
        const DrawnWindow drawn = Draw(notices, HeroNoticeLayer::Icons, view);
        std::vector<Box> frames;
        for (std::size_t slot = 0; slot < view.icons.size(); ++slot)
        {
            SCOPED_TRACE(std::format("{} slot {}", screen.width, slot));
            const auto left = static_cast<float>(view.icons[slot].left);
            const Box place{left, 1.0f, left + 20.0f, 25.0f};
            const std::optional<Hud::StatusIconBox> zone = notices.windows->IconBox(static_cast<int>(slot));
            ASSERT_TRUE(zone.has_value());
            EXPECT_TRUE(AreNear({zone->left, zone->top, zone->right, zone->bottom}, place, HalfAPixel));
            const auto frame =
                std::ranges::find_if(drawn.flats, [&place](const DrawnPiece& piece)
                                     { return IsInside(place, piece.box, 0.0f) && IsCentredOn(piece.box, place); });
            ASSERT_NE(frame, drawn.flats.end());
            EXPECT_TRUE(AreNear(frame->box, {left - 1.0f, 0.0f, left + 21.0f, 26.0f}, HalfAPixel));
            frames.push_back(frame->box);
        }
        ExpectApartInside(frames, {0.0f, 0.0f, 640.0f, 480.0f});
    }
}

// The square of its art, in its pixels, that `piece` draws.
glm::vec4 SquareOf(const Tests::GuiPiece& piece, const Data::Textures::Texture& art)
{
    glm::vec2 from{1.0e9f};
    glm::vec2 to{-1.0e9f};
    for (const Render::GuiVertex& vertex : piece.vertices)
    {
        from = glm::min(from, vertex.uv);
        to = glm::max(to, vertex.uv);
    }
    const glm::vec2 size(static_cast<float>(art.width), static_cast<float>(art.height));
    return {from.x * size.x, from.y * size.y, to.x * size.x, to.y * size.y};
}

// A skill the skin has painted shows its painting, as in the bar; the other statuses, the game's drawing. That one has
// a frame of its own, 5 texels at its sides and 3 over and under it, which stays out.
TEST_F(ExampleNoticesTest, AStatusShowsTheSkinsPaintingOrTheGamesDrawingWithoutItsFrame)
{
    constexpr int Cell = 9;
    struct Painted
    {
        const char* atlas;
        const char* file;
    };
    constexpr std::array<Painted, 3> Paintings{{{Hud::SkillAtlas, "habilidades.png"},
                                                {Hud::Skill2Atlas, "habilidades-2.png"},
                                                {Hud::CommandAtlas, "habilidades-ordenes.png"}}};
    Tests::HudNoticeDocuments notices(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(notices.Opened());
    const auto theDrawing = [&](const char* atlas, int cell) -> std::optional<Tests::GuiPiece>
    {
        Hud::HeroNoticesView view;
        view.icons.push_back({.left = 180, .atlas = atlas, .cell = cell});
        static_cast<void>(Draw(notices, HeroNoticeLayer::Icons, view));
        std::optional<Tests::GuiPiece> drawing;
        for (const Tests::GuiPiece& piece : Tests::PiecesOf(notices.documents.list))
        {
            if (!piece.command.texture.has_value() || piece.vertices.empty())
                continue;
            EXPECT_FALSE(drawing.has_value()) << "one drawing";
            drawing = piece;
        }
        return drawing;
    };
    for (const Painted& painting : Paintings)
    {
        SCOPED_TRACE(painting.file);
        const std::optional<Data::Textures::Texture> art = ExampleArtOf(ExampleRoot() / painting.file);
        ASSERT_TRUE(art.has_value());
        const std::optional<Tests::GuiPiece> drawing = theDrawing(painting.atlas, 3);
        ASSERT_TRUE(drawing.has_value());
        const auto texture = notices.documents.store.Find(*drawing->command.texture);
        ASSERT_TRUE(texture.has_value());
        EXPECT_TRUE(IsThePicture(texture->texture, *art));
        const glm::vec4 square = SquareOf(*drawing, *art);
        EXPECT_TRUE(IsInside({square.x, square.y, square.z, square.w}, {240.0f, 0.0f, 320.0f, 112.0f}, 0.6f));
    }
    const std::optional<Tests::GuiPiece> drawing = theDrawing(Hud::StatusAtlas, Cell);
    ASSERT_TRUE(drawing.has_value());
    const auto texture = notices.documents.store.Find(*drawing->command.texture);
    ASSERT_TRUE(texture.has_value());
    const glm::vec4 square = SquareOf(*drawing, texture->texture);
    EXPECT_TRUE(IsInside({square.x, square.y, square.z, square.w}, {37.0f, 39.0f, 59.0f, 66.0f}, 0.6f))
        << square.x << " " << square.y << " " << square.z << " " << square.w;
}

// Whole at the game's tops, one under the other, and against the same edge, also with much longer names.
TEST_F(ExampleNoticesTest, TheWarningsEndAtTheWorldsEdgeWithTheirWholeTexts)
{
    constexpr float InsideTheRow = 7.0f;
    for (const Core::PixelSize screen : Screens)
    {
        Tests::HudNoticeDocuments notices(screen, nullptr, std::string(Example));
        ASSERT_TRUE(notices.Opened());
        for (const std::string_view longer : {"", " de Couro Muito Usada"})
        {
            const DrawnWindow drawn = Draw(notices, HeroNoticeLayer::Warnings, EveryWarning(longer));
            std::vector<Box> rows;
            for (const int top : {4, 24, 47, 59, 71, 83})
            {
                SCOPED_TRACE(std::format("{} row {} {}", screen.width, top, longer));
                const DrawnPiece* text = TextOfTheRowAt(drawn, top);
                ASSERT_NE(text, nullptr);
                EXPECT_TRUE(AreNear(text->seen, text->box, HalfAPixel)) << "cut";
                EXPECT_NEAR(text->box.right, static_cast<float>(WorldRight) - InsideTheRow, 1.0f);
                rows.push_back(text->box);
            }
            ExpectApartInside(rows, {320.0f, 0.0f, static_cast<float>(WorldRight), 480.0f});
        }
    }
}

// Every row ends at the edge that the game gives (durabilityLeft), wherever its own place would be: with the trade
// open, which has no durability rows, left of its two windows; in a party, left of its list, which takes 60 off the
// edge and 50 off the helper's place.
TEST_F(ExampleNoticesTest, TheRowsShareTheirEdgeWithTheTradeOpenAndInAParty)
{
    constexpr int WithTheTrade = 260;
    constexpr int InAParty = WorldRight - 60;
    Hud::HeroNoticesView trade = EveryWarning();
    trade.ammo[0].left = WithTheTrade - 65;
    trade.helper.end = WithTheTrade - BeforeTheEdge;
    trade.durability = {.shown = false, .left = WithTheTrade, .rows = {}};
    Hud::HeroNoticesView party = EveryWarning();
    party.ammo[0].left = InAParty - 65;
    party.helper.end = WorldRight - 50 - BeforeTheEdge;
    party.durability.left = InAParty;
    const auto expectTheEdge = [](const DrawnWindow& drawn, int edge, std::vector<int> tops)
    {
        for (const int top : tops)
        {
            SCOPED_TRACE(std::format("edge {} row {}", edge, top));
            const DrawnPiece* text = TextOfTheRowAt(drawn, top);
            ASSERT_NE(text, nullptr);
            EXPECT_NEAR(text->box.right, static_cast<float>(edge) - 7.0f, 1.0f);
        }
    };
    for (const Core::PixelSize screen : Screens)
    {
        Tests::HudNoticeDocuments notices(screen, nullptr, std::string(Example));
        ASSERT_TRUE(notices.Opened());
        expectTheEdge(Draw(notices, HeroNoticeLayer::Warnings, trade), WithTheTrade, {4, 24});
        expectTheEdge(Draw(notices, HeroNoticeLayer::Warnings, party), InAParty, {4, 24, 47, 59, 71, 83});
    }
}

// The installation's Text.bmd has no name for the Fenrir (text 1916 is empty), so the skin says it.
TEST_F(ExampleNoticesTest, AHelperWithoutANameIsTheFenrir)
{
    Tests::HudNoticeDocuments notices(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(notices.Opened());
    Hud::HeroNoticesView view = EveryWarning();
    view.helper.text = "Fenrir";
    const DrawnWindow named = Draw(notices, HeroNoticeLayer::Warnings, view);
    view.helper.text.clear();
    const DrawnWindow nameless = Draw(notices, HeroNoticeLayer::Warnings, view);
    const DrawnPiece* expected = TextOfTheRowAt(named, view.helper.top);
    const DrawnPiece* text = TextOfTheRowAt(nameless, view.helper.top);
    ASSERT_NE(expected, nullptr);
    ASSERT_NE(text, nullptr);
    EXPECT_NEAR(text->box.left, expected->box.left, HalfAPixel);
    EXPECT_NEAR(text->box.right, expected->box.right, HalfAPixel);
}

// The summon's is farther in: the game gives it a place of its own.
TEST_F(ExampleNoticesTest, TheSummonsRowIsWhereTheGamePutsIt)
{
    constexpr int End = 490;
    Hud::HeroNoticesView view;
    view.summon = {.shown = true,
                   .end = End,
                   .top = 4,
                   .text = "Monstro invocado",
                   .gaugeLeft = 440.0f,
                   .gaugeTop = 16.0f,
                   .fill = 25};
    for (const Core::PixelSize screen : Screens)
    {
        Tests::HudNoticeDocuments notices(screen, nullptr, std::string(Example));
        ASSERT_TRUE(notices.Opened());
        const DrawnWindow drawn = Draw(notices, HeroNoticeLayer::Warnings, view);
        const DrawnPiece* text = TextOfTheRowAt(drawn, 4);
        ASSERT_NE(text, nullptr);
        EXPECT_NEAR(text->box.right, static_cast<float>(End + BeforeTheEdge) - 7.0f, 1.0f);
        ASSERT_EQ(drawn.art.size(), 1u) << "its life";
        EXPECT_NEAR(drawn.art[0].box.Width(), 25.75f, 1.0f);
    }
}

TEST_F(ExampleNoticesTest, TheKindsOfWearHaveAColourEach)
{
    Tests::HudNoticeDocuments notices(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(notices.Opened());
    const DrawnWindow drawn = Draw(notices, HeroNoticeLayer::Warnings, EveryWarning());
    std::vector<glm::vec4> colors;
    for (const int top : {47, 59, 71, 83})
    {
        const DrawnPiece* text = TextOfTheRowAt(drawn, top);
        ASSERT_NE(text, nullptr);
        EXPECT_EQ(std::ranges::find(colors, text->color), colors.end()) << top;
        colors.push_back(text->color);
    }
}

// The helper's and the macro's bars are as long as the game's fill, out of 50, inside their groove.
TEST_F(ExampleNoticesTest, TheBarsFollowTheGamesFill)
{
    Tests::HudNoticeDocuments notices(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(notices.Opened());
    const auto narrowest = [](const std::vector<DrawnPiece>& pieces, const Box& place)
    {
        float width = place.Width();
        for (const DrawnPiece& piece : pieces)
        {
            if (IsInside(piece.box, place, HalfAPixel) && piece.box.Height() < 3.0f)
                width = std::min(width, piece.box.Width());
        }
        return width;
    };
    Hud::HeroNoticesView view = EveryWarning();
    for (const int fill : {10, 25, 50})
    {
        SCOPED_TRACE(fill);
        view.helper.fill = fill;
        const float part = static_cast<float>(fill) / 50.0f;
        const DrawnWindow helper = Draw(notices, HeroNoticeLayer::Warnings, view);
        EXPECT_NEAR(narrowest(helper.art, {579.0f, 36.0f, 633.0f, 41.0f}), 51.5f * part, HalfAPixel);
        const DrawnWindow macro = Draw(notices, HeroNoticeLayer::Macro, AMacroAt(fill));
        EXPECT_NEAR(narrowest(macro.flats, {293.0f, 404.0f, 347.0f, 407.5f}), 50.0f * part, HalfAPixel);
    }
}

// The name is centred where the game centres its picture, under the hero's head, and fades with it.
TEST_F(ExampleNoticesTest, TheMapsNameIsWhereItsPictureWasAndFadesWithIt)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Tests::CursorDocuments documents(screen, nullptr, std::string(Example));
        ASSERT_NE(documents.banner, nullptr);
        const Render::CanvasTransform on = Tests::HudOf(screen);
        const Hud::MapBannerView view{.shown = true,
                                      .image = "Data/Interface/loren.tga",
                                      .name = "Vale de Loren",
                                      .opacity = 1.0f,
                                      .left = (static_cast<float>(on.area.width) - 166.0f) / 2.0f,
                                      .top = static_cast<float>(on.area.height) * 220.0f / 480.0f};
        documents.Draw(view, screen);
        const DrawnWindow drawn = ReadTheList(documents.skinned, on, {}, m_art);
        Tests::ExpectNoWarning(documents.skinned.sink);
        ASSERT_FALSE(drawn.texts.empty());
        ASSERT_EQ(drawn.flats.size(), 2u) << "the line, in two halves";
        const DrawnPiece& name = drawn.texts.back();
        EXPECT_NEAR(MiddleOf(name.box).x, 320.0f, 1.0f);
        EXPECT_NEAR(drawn.flats[0].box.right, 320.0f, HalfAPixel);
        EXPECT_NEAR(drawn.flats[1].box.left, 320.0f, HalfAPixel);
        EXPECT_GE(drawn.flats[0].box.top, name.box.bottom);

        Hud::MapBannerView fading = view;
        fading.opacity = 0.5f;
        documents.Draw(fading, screen);
        const DrawnWindow half = ReadTheList(documents.skinned, on, {}, m_art);
        ASSERT_EQ(half.texts.size(), drawn.texts.size());
        EXPECT_NEAR(half.texts.back().color.a, name.color.a / 2.0f, 0.01f);

        // Without its name in the texts, not even the line; without its picture, the game shows nothing.
        Hud::MapBannerView nameless = view;
        nameless.name.clear();
        EXPECT_TRUE(documents.Draw(nameless, screen).empty());
        fading.image.clear();
        EXPECT_TRUE(documents.Draw(fading, screen).empty());
        Tests::ExpectNoWarning(documents.skinned.sink);
    }
}

// A number is in the game's place, as large and of its colour, and it is drawn with the skin's digits.
TEST_F(ExampleNoticesTest, TheDamageIsTheSkinsDigitsInTheGamesPlaces)
{
    constexpr float Cell = 48.0f;
    const std::optional<Data::Textures::Texture> digits = ExampleArtOf(ExampleRoot() / "numeros.png");
    ASSERT_TRUE(digits.has_value());
    const auto width = static_cast<float>(digits->width);
    const auto height = static_cast<float>(digits->height);
    Combat::DamageView view;
    view.glyphs = {{.left = 300, .top = 200, .width = 24, .height = 24, .digit = 0, .tint = {1, 0, 0, 1}},
                   {.left = 312, .top = 200, .width = 24, .height = 24, .digit = 7, .tint = {0, 1, 0.5f, 1}},
                   {.left = 400,
                    .top = 300,
                    .width = 48,
                    .height = 22,
                    .digit = Combat::MissGlyph,
                    .tint = {0.5f, 0.5f, 0.5f, 1}}};
    const std::array<glm::vec4, 3> squares{glm::vec4{0.0f, 0.0f, Cell, Cell},
                                           glm::vec4{7.0f * Cell, 0.0f, 8.0f * Cell, Cell},
                                           glm::vec4{0.0f, 51.0f, 96.0f, 96.0f}};
    Tests::DamageDocuments documents(FullHdScreen, std::string(Example));
    ASSERT_NE(documents.window, nullptr);
    documents.Show(view, {0, 0, FullHdScreen.width, FullHdScreen.height});
    Tests::ExpectNoWarning(documents.skinned.sink);

    std::vector<Render::GuiVertex> vertices;
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.skinned.list))
    {
        ASSERT_TRUE(piece.command.texture.has_value());
        const auto texture = documents.skinned.store.Find(*piece.command.texture);
        ASSERT_TRUE(texture.has_value());
        EXPECT_TRUE(IsThePicture(texture->texture, *digits));
        vertices.insert(vertices.end(), piece.vertices.begin(), piece.vertices.end());
    }
    const std::size_t each = vertices.size() / view.glyphs.size();
    ASSERT_EQ(vertices.size() % view.glyphs.size(), 0u);
    ASSERT_GE(each, 4u);
    for (std::size_t glyph = 0; glyph < view.glyphs.size(); ++glyph)
    {
        SCOPED_TRACE(glyph);
        glm::vec2 from{1.0e9f};
        glm::vec2 to{-1.0e9f};
        for (std::size_t corner = glyph * each; corner < (glyph + 1) * each; ++corner)
        {
            from = glm::min(from, vertices[corner].uv);
            to = glm::max(to, vertices[corner].uv);
            EXPECT_NEAR(vertices[corner].color.g, view.glyphs[glyph].tint.green, 0.01f);
        }
        const glm::vec4& square = squares[glyph];
        EXPECT_NEAR(from.x * width, square.x, 0.6f);
        EXPECT_NEAR(to.x * width, square.z, 0.6f);
        EXPECT_NEAR(std::min(from.y, to.y) * height, square.y, 0.6f);
        EXPECT_NEAR(std::max(from.y, to.y) * height, square.w, 0.6f);
    }
}
} // namespace
} // namespace Client::GameGui
