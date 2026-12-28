#include "Chat/BubblesView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/BubbleWindows.h"
#include "Gui/SkinFiles.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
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

// The example skin's texts over the world: the names, the balloons and the shops' signs over the heads. The game
// measures each head's box, spreads the boxes and takes the right click on them; the skin puts a plate on its middle.
namespace Client::GameGui
{
namespace
{
using std::chrono::milliseconds;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, FullHdScreen}};
constexpr std::array<std::string_view, 7> NameKinds{"npc",      "heroe",   "heroe-menor",  "comun",
                                                    "aviso-pk", "asesino", "asesino-mayor"};
constexpr float Pixel = 1.0f;
constexpr milliseconds FrameTime{40};
// Draws that end any change of the skin's.
constexpr int Settled = 15;

// A box's rows, as the game measures its own letters at `screen`.
int RowsAt(Core::PixelSize screen)
{
    return screen == FullHdScreen ? 20 : 14;
}

// The example's files without the attribute that joins a document's draws, so that a plate and a text are a draw each.
class DrawsApart final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        constexpr std::string_view Joined = " mu-merge=\"true\"";
        std::optional<std::string> read = m_files.Read(path);
        if (const std::size_t at = read ? read->find(Joined) : std::string::npos; at != std::string::npos)
            read->erase(at, Joined.size());
        return read;
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    Gui::FolderSkinFiles m_files{Tests::RepoDataDir().parent_path() / "Interface"};
};

Chat::BubbleLineView LineOf(std::string_view text, std::string_view kind, int top, int rows)
{
    Chat::BubbleLineView line;
    line.top = top;
    line.text = text;
    line.rows = rows;
    line.textKind = kind;
    line.backgroundKind = "otro";
    line.prefixKind = "otro";
    return line;
}

// A name alone, in a box of `width` columns from (`left`, `top`).
Chat::BubbleView NameOf(std::string_view name, std::string_view kind, int left, int top, int width, int rows)
{
    Chat::BubbleView bubble;
    bubble.left = left;
    bubble.top = top;
    bubble.width = width;
    bubble.lines = {LineOf(name, kind, top, rows)};
    return bubble;
}

// A guild's member: the guild over the name.
Chat::BubbleView MemberOf(std::string_view guild, std::string_view relation, int left, int top, int rows)
{
    Chat::BubbleView bubble = NameOf("Zorzal", "comun", left, top + rows, 200, rows);
    bubble.top = top;
    Chat::BubbleLineView line = LineOf(guild, "comun", top, rows);
    line.prefixColumns = 200;
    line.prefixKind = relation;
    bubble.lines.insert(bubble.lines.begin(), std::move(line));
    return bubble;
}

// Someone who says two lines, the second fading.
Chat::BubbleView TalkerAt(int left, int top, int rows)
{
    Chat::BubbleView bubble = NameOf("Tacuara", "comun", left, top, 180, rows);
    bubble.lines.push_back(LineOf("olá, você vem", "linea", top + rows, rows));
    bubble.lines.push_back(LineOf("à maçã?", "apagada", top + 2 * rows, rows));
    return bubble;
}

// A shop owner's name: the shop's row is two over the corner, its word at the left and its title at the right.
Chat::BubbleView OwnerAt(int left, int top, int rows, bool chosen)
{
    Chat::BubbleView bubble = NameOf("Hornero", "comun", left, top, 160, rows);
    bubble.shop = Chat::BubbleShopView{.top = top - 2 * rows,
                                       .header = "[Tienda]",
                                       .headerWidth = 60,
                                       .title = "Alas y joyas",
                                       .rows = rows,
                                       .headerKind = "cabecera",
                                       .nameKind = "nombre",
                                       .chosen = chosen,
                                       .clampY = false};
    return bubble;
}

PersonalShop::ShopSignView SignAt(int left, int top, int rows, bool chosen)
{
    return {.rows = {{.left = left,
                      .top = top,
                      .width = 60,
                      .rows = rows,
                      .text = "[Tienda]",
                      .bold = true,
                      .kind = "cabecera"},
                     {.left = left + 60,
                      .top = top,
                      .width = 70,
                      .rows = rows,
                      .text = "Zorzal",
                      .bold = true,
                      .kind = "nombre"},
                     {.left = left,
                      .top = top + rows,
                      .width = 130,
                      .rows = rows,
                      .text = "Pociones",
                      .bold = false,
                      .kind = "linea"}},
            .chosen = chosen};
}

struct WorldDocuments
{
    explicit WorldDocuments(Core::PixelSize screen, const Gui::ISkinFiles* files)
        : on(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Projected)),
          documents(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          heads(documents.OpenWindows<BubbleWindows>())
    {
    }

    Render::CanvasTransform on;
    Tests::SkinDocuments documents;
    std::unique_ptr<BubbleWindows> heads;
};

class ExampleWorldTest : public ::testing::Test
{
protected:
    // The heads' documents at `screen`, each draw apart. One at a time: the process has one RmlUi.
    [[nodiscard]] std::unique_ptr<WorldDocuments> Open(Core::PixelSize screen) const
    {
        auto world = std::make_unique<WorldDocuments>(screen, &m_apart);
        EXPECT_NE(world->heads, nullptr);
        return world;
    }

    // What the names' document drew, in pixels of the screen.
    [[nodiscard]] DrawnWindow Draw(WorldDocuments& world, const Chat::BubblesView& view) const
    {
        world.heads->ShowTheBubbles(view, world.on);
        world.documents.list.ClearCommands();
        world.heads->DrawTheBubbles(world.on, world.documents.list);
        return Read(world);
    }

    [[nodiscard]] DrawnWindow Draw(WorldDocuments& world, const PersonalShop::ShopSignsView& view) const
    {
        world.heads->ShowTheSigns(view, Render::Color{1.0f, 1.0f, 1.0f, 1.0f}, Render::BlendMode::Alpha, world.on);
        world.documents.list.ClearCommands();
        world.heads->DrawTheSigns(world.on, world.documents.list);
        return Read(world);
    }

    // The last of `frames` draws of `view`.
    template <typename View>
    [[nodiscard]] DrawnWindow DrawFrames(WorldDocuments& world, const View& view, int frames) const
    {
        DrawnWindow drawn;
        for (int frame = 0; frame < frames; ++frame)
        {
            drawn = Draw(world, view);
            world.documents.clock.Advance(FrameTime);
        }
        return drawn;
    }

private:
    [[nodiscard]] DrawnWindow Read(WorldDocuments& world) const
    {
        // The reference screen's own canvas: its units are the pixels.
        return ReadTheList(world.documents, Render::CanvasTransform{}, {}, m_art);
    }

    DrawsApart m_apart;
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

// The box that holds all of `pieces`.
Box HullOf(const std::vector<DrawnPiece>& pieces)
{
    Box hull = pieces.empty() ? Box{} : pieces.front().box;
    for (const DrawnPiece& piece : pieces)
        hull = {std::min(hull.left, piece.box.left), std::min(hull.top, piece.box.top),
                std::max(hull.right, piece.box.right), std::max(hull.bottom, piece.box.bottom)};
    return hull;
}

float MiddleXOf(const Box& box)
{
    return MiddleOf(box).x;
}

TEST_F(ExampleWorldTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    constexpr std::array<std::string_view, 2> Files{"globos", "carteles"};
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const int rows = RowsAt(screen);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        Chat::BubblesView view;
        for (std::size_t kind = 0; kind < NameKinds.size(); ++kind)
            view.bubbles.push_back(
                NameOf("Quebracho7", NameKinds[kind], 40, 40 + static_cast<int>(kind) * 40, 110, rows));
        for (const std::string_view relation : {"propio", "aliado", "sin-gremio-ambos", "rival", "otro"})
            view.bubbles.push_back(MemberOf("[Horneros] Miembro", relation, 300, 300, rows));
        view.bubbles.push_back(TalkerAt(600, 200, rows));
        view.bubbles.push_back(OwnerAt(600, 400, rows, false));
        view.bubbles.push_back(OwnerAt(600, 600, rows, true));
        // A name is one text; a guild's member two; the talker three; an owner its shop's word, its title and its name.
        EXPECT_EQ(Draw(*world, view).texts.size(), 7u + 5u * 2u + 3u + 2u * 3u);
        const PersonalShop::ShopSignsView signs{.signs = {SignAt(40, 40, rows, false), SignAt(40, 200, rows, true)}};
        EXPECT_EQ(Draw(*world, signs).texts.size(), 2u * 3u);
        // Nobody left in view.
        EXPECT_TRUE(Draw(*world, Chat::BubblesView{}).texts.empty());
        EXPECT_TRUE(Draw(*world, PersonalShop::ShopSignsView{}).texts.empty());
        ExpectTheExamplesOwnFiles(*world->documents.host, Files);
        Tests::ExpectNoWarning(world->documents.sink);
    }
}

// The plate stays on the head: on the middle of the box that the game measured, and no taller, whatever the letters.
TEST_F(ExampleWorldTest, APlateIsOnTheMiddleOfTheGamesBox)
{
    constexpr int Left = 300;
    constexpr int Top = 200;
    for (const Core::PixelSize screen : Screens)
    {
        const int rows = RowsAt(screen);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        for (const int width : {30, 110, 260})
        {
            SCOPED_TRACE(std::format("{} columns at {}", width, screen.width));
            const float middle = static_cast<float>(Left) + static_cast<float>(width) / 2.0f;
            const DrawnWindow name = Draw(*world, Chat::BubblesView{{NameOf("Añá", "comun", Left, Top, width, rows)}});
            ASSERT_FALSE(name.texts.empty());
            EXPECT_NEAR(MiddleXOf(name.texts.front().box), middle, 2.0f * Pixel);
            const Box plate = HullOf(name.flats);
            EXPECT_NEAR(MiddleXOf(plate), middle, 2.0f * Pixel);
            EXPECT_NEAR(plate.top, static_cast<float>(Top), Pixel);
            EXPECT_NEAR(plate.bottom, static_cast<float>(Top + rows), Pixel);
        }
        const DrawnWindow owner = Draw(*world, Chat::BubblesView{{OwnerAt(Left, Top, rows, false)}});
        EXPECT_NEAR(MiddleXOf(HullOf(owner.flats)), static_cast<float>(Left) + 80.0f, 2.0f * Pixel);
        EXPECT_NEAR(HullOf(owner.flats).top, static_cast<float>(Top - 2 * rows), Pixel);
        const DrawnWindow sign = Draw(*world, PersonalShop::ShopSignsView{{SignAt(Left, Top, rows, false)}});
        EXPECT_NEAR(MiddleXOf(HullOf(sign.flats)), static_cast<float>(Left) + 65.0f, 2.0f * Pixel);
        EXPECT_NEAR(HullOf(sign.flats).top, static_cast<float>(Top), 2.0f * Pixel);
        EXPECT_NEAR(HullOf(sign.flats).bottom, static_cast<float>(Top + 2 * rows), 2.0f * Pixel);
    }
}

// The plate of a balloon has a row for each of the game's, one under the other, and holds them all.
TEST_F(ExampleWorldTest, ABalloonHoldsItsRows)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const int rows = RowsAt(screen);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        const DrawnWindow drawn = Draw(*world, Chat::BubblesView{{TalkerAt(300, 200, rows)}});
        ASSERT_EQ(drawn.texts.size(), 3u);
        const Box plate = HullOf(drawn.flats);
        EXPECT_NEAR(plate.Height(), static_cast<float>(3 * rows), 3.0f * Pixel);
        for (std::size_t row = 0; row < drawn.texts.size(); ++row)
        {
            const Box& text = drawn.texts[row].box;
            EXPECT_TRUE(IsInside(text, plate, Pixel)) << ::testing::PrintToString(text);
            const float top = 200.0f + static_cast<float>(static_cast<int>(row) * rows);
            EXPECT_TRUE(IsInside(text, {0.0f, top, 1000.0f, top + static_cast<float>(rows)}, Pixel)) << row;
        }
    }
}

// A shop's word and its title are side by side, as the game has them, also when the skin's letters are wider.
TEST_F(ExampleWorldTest, AShopsWordAndItsTitleAreOneRow)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        Chat::BubbleView owner = OwnerAt(300, 200, RowsAt(screen), false);
        owner.width = 110;
        owner.shop->title = "Alas, joyas y pociones";
        const DrawnWindow drawn = Draw(*world, Chat::BubblesView{{owner}});
        ASSERT_EQ(drawn.texts.size(), 3u);
        EXPECT_LT(std::abs(drawn.texts[0].box.top - drawn.texts[1].box.top), 4.0f * Pixel);
        EXPECT_LT(drawn.texts[0].box.right, drawn.texts[1].box.left) << "a gap between them";
    }
}

// Each kind the game tells apart by its color has one of its own.
TEST_F(ExampleWorldTest, EachKindHasAColorOfItsOwn)
{
    // As far apart as two colors of a text must be, of the 3 a color has.
    constexpr float LeastApart = 0.15f;
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    const auto expectApart = [LeastApart](const std::vector<std::pair<std::string_view, glm::vec4>>& colors)
    {
        for (std::size_t one = 0; one < colors.size(); ++one)
        {
            for (std::size_t other = one + 1; other < colors.size(); ++other)
                EXPECT_GT(glm::distance(colors[one].second, colors[other].second), LeastApart)
                    << colors[one].first << " and " << colors[other].first;
        }
    };
    std::vector<std::pair<std::string_view, glm::vec4>> names;
    for (const std::string_view kind : NameKinds)
    {
        const DrawnWindow drawn =
            DrawFrames(*world, Chat::BubblesView{{NameOf("Tero", kind, 300, 200, 60, 20)}}, Settled);
        ASSERT_EQ(drawn.texts.size(), 1u) << kind;
        names.emplace_back(kind, drawn.texts.front().color);
    }
    expectApart(names);
    std::vector<std::pair<std::string_view, glm::vec4>> guilds;
    for (const std::string_view relation : {"aliado", "rival", "otro"})
    {
        const DrawnWindow drawn =
            DrawFrames(*world, Chat::BubblesView{{MemberOf("[Teros]", relation, 300, 200, 20)}}, Settled);
        ASSERT_EQ(drawn.texts.size(), 2u) << relation;
        guilds.emplace_back(relation, drawn.texts.front().color);
    }
    expectApart(guilds);
}

// The longest name a guild's member has, with its accents: each letter is there, on the plate.
TEST_F(ExampleWorldTest, LongAndAccentedTextsAreWhole)
{
    constexpr std::string_view Plain = "[Nandutis] Assistente do mestre da alianca";
    constexpr std::string_view Accented = "[Ñandutís] Assistente do méstre da aliança";
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        const auto drawnOf = [&](std::string_view guild)
        { return Draw(*world, Chat::BubblesView{{MemberOf(guild, "aliado", 300, 200, RowsAt(screen))}}); };
        const DrawnWindow plain = drawnOf(Plain);
        const DrawnWindow accented = drawnOf(Accented);
        ASSERT_EQ(plain.texts.size(), 2u);
        ASSERT_EQ(accented.texts.size(), 2u);
        EXPECT_EQ(accented.texts.front().glyphs, plain.texts.front().glyphs);
        EXPECT_GE(accented.texts.front().glyphs, 37u) << "one for each letter";
        EXPECT_TRUE(IsInside(accented.texts.front().box, HullOf(accented.flats), Pixel));
    }
}

// The game swaps the colors of the row under the mouse in three draws of six: the light stays between them.
TEST_F(ExampleWorldTest, TheRowUnderTheMouseLightsUpAndGoesOutSlowly)
{
    constexpr int ThreeDraws = 3;
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    Chat::BubblesView still{{NameOf("Tero", "comun", 300, 200, 60, 20)}};
    Chat::BubblesView under = still;
    under.bubbles.front().hovered = true;
    under.bubbles.front().lines.front().swapped = true;
    const std::size_t flats = DrawFrames(*world, still, Settled).flats.size();
    const float lit = DrawFrames(*world, under, ThreeDraws).flats.back().color.a;
    const DrawnWindow between = DrawFrames(*world, still, ThreeDraws);
    ASSERT_EQ(between.flats.size(), flats + 1) << "the light is still there";
    EXPECT_GT(between.flats.back().color.a, 0.3f * lit);
    EXPECT_EQ(DrawFrames(*world, still, Settled).flats.size(), flats) << "and goes";
}

// What was said long ago fades before it goes, and a chosen shop's plate is another.
TEST_F(ExampleWorldTest, AFadingLineIsDimmerAndAChosenShopIsLit)
{
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    const DrawnWindow talker = DrawFrames(*world, Chat::BubblesView{{TalkerAt(300, 200, 20)}}, Settled);
    ASSERT_EQ(talker.texts.size(), 3u);
    EXPECT_LT(talker.texts[2].color.a, 0.7f * talker.texts[1].color.a);
    const auto plateOf = [&](bool chosen)
    {
        const PersonalShop::ShopSignsView view{{SignAt(300, 200, 20, chosen)}};
        return DrawFrames(*world, view, Settled).flats.front().color;
    };
    EXPECT_GT(glm::distance(plateOf(true), plateOf(false)), 0.1f);
}

// The heads that stand still are the same meshes in the next frame, and those that move only move.
TEST_F(ExampleWorldTest, NothingIsMadeAgainWhenNothingChanged)
{
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    Chat::BubblesView view{{NameOf("Tero", "npc", 300, 200, 60, 20), TalkerAt(500, 300, 20)}};
    const auto meshesAfter = [&](const Chat::BubblesView& shown)
    {
        EXPECT_FALSE(DrawFrames(*world, shown, 1).texts.empty());
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : world->documents.list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    };
    EXPECT_FALSE(DrawFrames(*world, view, Settled).texts.empty());
    const std::vector<Render::GuiMeshId> before = meshesAfter(view);
    EXPECT_EQ(meshesAfter(view), before);
    for (Chat::BubbleView& bubble : view.bubbles)
    {
        bubble.left += 3;
        for (Chat::BubbleLineView& line : bubble.lines)
            line.top += 3;
        bubble.top += 3;
    }
    EXPECT_EQ(meshesAfter(view), before);
}

// The documents as the game reads them: forty names apart are drawn in a handful of commands.
TEST_F(ExampleWorldTest, ACrowdIsDrawnInAFewCommands)
{
    constexpr std::size_t Most = 4;
    WorldDocuments world(FullHdScreen, nullptr);
    ASSERT_NE(world.heads, nullptr);
    Chat::BubblesView view;
    for (int head = 0; head < 40; ++head)
        view.bubbles.push_back(NameOf("Quebracho7", "comun", 200 * (head % 8), 100 * (head / 8), 100, 20));
    world.heads->ShowTheBubbles(view, world.on);
    world.heads->DrawTheBubbles(world.on, world.documents.list);
    EXPECT_FALSE(world.documents.list.Commands().empty());
    EXPECT_LE(world.documents.list.Commands().size(), Most);
}
} // namespace
} // namespace Client::GameGui
