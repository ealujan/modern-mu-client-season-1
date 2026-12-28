#include "Chat/BubblesView.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/BubbleWindows.h"
#include "Gui/SkinFiles.h"
#include "Gui/WorldLabelWindows.h"
#include "Hud/WorldLabelsView.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Tooltips/FloorItemNames.h"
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

// The example skin's texts over the world: the names, the balloons and the shops' signs over the heads, the names of
// the floor's items, of the monster under the mouse and of the gates, and the stones' life bars. The game measures each
// text's box, spreads the boxes and takes the clicks on them; the skin puts a plate on its middle.
namespace Client::GameGui
{
namespace
{
using std::chrono::milliseconds;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 4> Screens{{{640, 480}, {1024, 768}, FullHdScreen, {2560, 1440}}};
constexpr std::array<std::string_view, 7> NameKinds{"npc",      "heroe",   "heroe-menor",  "comun",
                                                    "aviso-pk", "asesino", "asesino-mayor"};
constexpr float Pixel = 1.0f;
constexpr milliseconds FrameTime{40};
// Draws that end any change of the skin's.
constexpr int Settled = 15;

// A box's rows, as the game measures its own letters at `screen`.
int RowsAt(Core::PixelSize screen)
{
    return Render::Text::FontStepFor(Render::ScreenLayout::For(screen));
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

// The floor's names, one of each kind, one under the other.
Hud::WorldNamesView OneOfEachFloorKind()
{
    using enum Tooltips::FloorNameKind;
    Hud::WorldNamesView view;
    for (const Tooltips::FloorNameKind kind :
         {White, Gold, Archangel, Excellent, LevelZero, LowLevel, MiddleLevel, HighLevel, SetItem})
        view.floor.push_back({.text = "Poción",
                              .kind = kind,
                              .bold = kind == SetItem,
                              .left = 100,
                              .top = 60 + 20 * static_cast<std::int32_t>(view.floor.size())});
    return view;
}

struct WorldDocuments
{
    explicit WorldDocuments(Core::PixelSize screen, const Gui::ISkinFiles* files)
        : on(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Projected)),
          documents(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          heads(documents.OpenWindows<BubbleWindows>()), labels(documents.OpenWindows<WorldLabelWindows>())
    {
    }

    Render::CanvasTransform on;
    Tests::SkinDocuments documents;
    std::unique_ptr<BubbleWindows> heads;
    std::unique_ptr<WorldLabelWindows> labels;
};

class ExampleWorldTest : public ::testing::Test
{
protected:
    // The heads' documents at `screen`, each draw apart. One at a time: the process has one RmlUi.
    [[nodiscard]] std::unique_ptr<WorldDocuments> Open(Core::PixelSize screen) const
    {
        auto world = std::make_unique<WorldDocuments>(screen, &m_apart);
        EXPECT_NE(world->heads, nullptr);
        EXPECT_NE(world->labels, nullptr);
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

    [[nodiscard]] DrawnWindow Draw(WorldDocuments& world, const Hud::WorldNamesView& view) const
    {
        world.labels->ShowTheNames(view, world.on);
        return DrawLayer(world, WorldLabelLayer::Names);
    }

    [[nodiscard]] DrawnWindow Draw(WorldDocuments& world, const Hud::WorldTextsView& view) const
    {
        world.labels->ShowTheTexts(view, world.on);
        return DrawLayer(world, WorldLabelLayer::Texts);
    }

    [[nodiscard]] DrawnWindow Draw(WorldDocuments& world, const Hud::LifeBarsView& view) const
    {
        world.labels->ShowTheLifeBars(view, world.on);
        return DrawLayer(world, WorldLabelLayer::LifeBars);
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
    [[nodiscard]] DrawnWindow DrawLayer(WorldDocuments& world, WorldLabelLayer layer) const
    {
        world.documents.list.ClearCommands();
        world.labels->Draw(layer, world.on, world.documents.list);
        return Read(world);
    }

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

// All that `drawn` has: the plates, the texts and the balloon's tail.
Box HullOf(const DrawnWindow& drawn)
{
    std::vector<DrawnPiece> pieces = drawn.flats;
    pieces.insert(pieces.end(), drawn.texts.begin(), drawn.texts.end());
    pieces.insert(pieces.end(), drawn.art.begin(), drawn.art.end());
    return HullOf(pieces);
}

// The texts' colors and then the plates'.
std::vector<glm::vec4> ColorsOf(const DrawnWindow& drawn)
{
    std::vector<glm::vec4> colors;
    for (const DrawnPiece& text : drawn.texts)
        colors.push_back(text.color);
    for (const DrawnPiece& flat : drawn.flats)
        colors.push_back(flat.color);
    return colors;
}

// Inside the sides of `screen`, over the row where the game's draw holds a box (BoxedQuad) and over the Hud's bar.
Box HeldInsideOf(Core::PixelSize screen)
{
    constexpr int BarRows = 47;
    constexpr float BarTop = 432.0f;
    const auto gamesLimit = static_cast<float>(screen.height - screen.height * BarRows / Render::ReferenceWidth);
    const float bar = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud).Y(BarTop);
    return {0.0f, 0.0f, static_cast<float>(screen.width), std::min(gamesLimit, bar)};
}

// `bubble` with its corner at (`left`, `top`), each box held as the game's are.
Chat::BubbleView MovedTo(Chat::BubbleView bubble, int left, int top)
{
    const int down = top - bubble.top;
    bubble.left = left;
    bubble.top = top;
    for (Chat::BubbleLineView& line : bubble.lines)
    {
        line.top += down;
        line.clampY = true;
    }
    if (bubble.shop)
    {
        bubble.shop->top += down;
        bubble.shop->clampY = true;
    }
    return bubble;
}

// A head of each make, in boxes as wide as the game's own letters have on a small screen, where the skin's are wider.
std::vector<std::pair<std::string_view, Chat::BubbleView>> NarrowHeads(int rows)
{
    std::vector<std::pair<std::string_view, Chat::BubbleView>> heads{
        {"a name", NameOf("Quebracho7", "comun", 0, 0, 0, rows)},
        {"a guild's member", MemberOf("[Horneros] Miembro", "aliado", 0, 0, rows)},
        {"one line said", TalkerAt(0, 0, rows)},
        {"two lines said", TalkerAt(0, 0, rows)},
        {"a shop's owner", OwnerAt(0, 0, rows, false)}};
    heads[2].second.lines.pop_back();
    // In rows: the letters' width follows their height.
    constexpr std::array<int, 5> Widths{4, 6, 4, 4, 9};
    for (std::size_t head = 0; head < heads.size(); ++head)
        heads[head].second.width = Widths[head] * rows;
    return heads;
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
        view.bubbles.push_back(TalkerAt(400, 40, rows));
        view.bubbles.push_back(OwnerAt(400, 200, rows, false));
        view.bubbles.push_back(OwnerAt(400, 320, rows, true));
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

// The game's draw holds each box inside the screen: a plate stays there whole, with its ends, its border and its tail,
// also when it is wider than the box.
TEST_F(ExampleWorldTest, APlateIsHeldInsideTheScreen)
{
    constexpr int Past = 40;
    for (const Core::PixelSize screen : Screens)
    {
        const int rows = RowsAt(screen);
        const auto world = Open(screen);
        ASSERT_NE(world->heads, nullptr);
        for (const auto& [name, head] : NarrowHeads(rows))
        {
            const int right = screen.width - head.width;
            const int middle = screen.height / 2;
            for (const auto& [left, top] :
                 {std::pair{right + Past, middle}, std::pair{right, middle}, std::pair{right - 4, middle},
                  std::pair{-Past, middle}, std::pair{0, middle}, std::pair{4, middle}, std::pair{300, -Past},
                  std::pair{300, screen.height - rows}, std::pair{right + Past, screen.height - rows}})
            {
                const Box drawn = HullOf(Draw(*world, Chat::BubblesView{{MovedTo(head, left, top)}}));
                EXPECT_TRUE(IsInside(drawn, HeldInsideOf(screen), 0.0f))
                    << name << " at " << left << ", " << top << " of " << screen.width << ": "
                    << ::testing::PrintToString(drawn);
            }
        }
    }
}

// Walking to the edge, a plate stops there: it never moves more than its owner.
TEST_F(ExampleWorldTest, APlateReachesTheEdgeWithoutAJump)
{
    constexpr int Around = 40;
    const int rows = RowsAt(FullHdScreen);
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    for (const int edge : {0, FullHdScreen.width - NarrowHeads(rows).back().second.width})
    {
        std::optional<float> before;
        for (int left = edge - Around; left <= edge + Around; ++left)
        {
            Chat::BubbleView head = NarrowHeads(rows).back().second;
            const float now = MiddleXOf(HullOf(Draw(*world, Chat::BubblesView{{MovedTo(std::move(head), left, 500)}})));
            EXPECT_LE(std::abs(now - before.value_or(now)), Pixel) << left;
            before = now;
        }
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

// The game's list holds only the heads in view: when one leaves it or comes in, the others are another element's. None
// passes its color to the next, which says who is a murderer.
TEST_F(ExampleWorldTest, AHeadHasItsOwnColorsWhenTheListShifts)
{
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->heads, nullptr);
    Chat::BubblesView heads;
    for (const std::string_view kind : {"asesino-mayor", "comun", "asesino", "npc", "heroe", "aviso-pk"})
        heads.bubbles.push_back(NameOf("Tero", kind, 300, 200, 60, 20));
    for (const std::string_view relation : {"rival", "otro", "propio", "aliado"})
        heads.bubbles.push_back(MemberOf("[Teros]", relation, 300, 300, 20));
    for (const bool chosen : {true, false})
        heads.bubbles.push_back(OwnerAt(500, 200, 20, chosen));
    heads.bubbles.push_back(TalkerAt(500, 400, 20));
    heads.bubbles.push_back(NameOf("Tero", "comun", 300, 200, 60, 20));
    const auto expectSettled = [&](const auto& view)
    {
        const std::vector<glm::vec4> first = ColorsOf(DrawFrames(*world, view, 1));
        EXPECT_FALSE(first.empty());
        EXPECT_EQ(first, ColorsOf(DrawFrames(*world, view, Settled)));
    };
    EXPECT_FALSE(DrawFrames(*world, heads, Settled).texts.empty());
    const Chat::BubbleView leaves = heads.bubbles.front();
    heads.bubbles.erase(heads.bubbles.begin());
    expectSettled(heads);
    heads.bubbles.insert(heads.bubbles.begin(), leaves);
    expectSettled(heads);

    PersonalShop::ShopSignsView signs{{SignAt(300, 200, 20, true), SignAt(600, 200, 20, false)}};
    EXPECT_FALSE(DrawFrames(*world, signs, Settled).texts.empty());
    signs.signs.erase(signs.signs.begin());
    expectSettled(signs);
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
    for (const std::string_view relation : {"propio", "aliado", "rival", "otro"})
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

TEST_F(ExampleWorldTest, EveryLabelIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto world = Open(screen);
        ASSERT_NE(world->labels, nullptr);
        Hud::WorldNamesView names = OneOfEachFloorKind();
        names.monster = {.shown = true, .text = "Dragón", .center = 320, .bold = true};
        EXPECT_EQ(Draw(*world, names).texts.size(), names.floor.size() + 1);
        EXPECT_EQ(Draw(*world, Hud::WorldTextsView{{{.text = "Kalima 1", .x = 200, .y = 90}}}).texts.size(), 1u);
        EXPECT_FALSE(Draw(*world, Hud::LifeBarsView{{{.left = 100.0f, .top = 50.0f, .fill = 25}}}).flats.empty());
        // Nothing left in view.
        EXPECT_TRUE(Draw(*world, Hud::WorldNamesView{}).texts.empty());
        EXPECT_TRUE(Draw(*world, Hud::WorldTextsView{}).texts.empty());
        EXPECT_TRUE(Draw(*world, Hud::LifeBarsView{}).flats.empty());
        ExpectTheExamplesOwnFiles(*world->documents.host, WorldLabelDocuments);
        Tests::ExpectNoWarning(world->documents.sink);
    }
}

// The game places a floor's name by its left, with the width of its own letters, and a monster's or a gate's by its
// middle: the skin's are on the same middles, on a plate as tall as the game's box.
TEST_F(ExampleWorldTest, ALabelIsOnTheMiddleOfTheGamesBox)
{
    // The fake letters of the game.
    constexpr int LetterWidth = 6;
    constexpr int LetterRows = 13;
    constexpr std::string_view Text = "Espada del Ñandú";
    constexpr int Letters = 16;
    constexpr int Left = 100;
    constexpr int Top = 80;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto world = Open(screen);
        ASSERT_NE(world->labels, nullptr);
        const auto expectOn = [&](const DrawnWindow& drawn, float middle, float top)
        {
            ASSERT_EQ(drawn.texts.size(), 1u);
            ASSERT_EQ(drawn.flats.size(), 1u);
            EXPECT_NEAR(MiddleXOf(drawn.texts.front().box), middle, 2.0f * Pixel);
            const Box& plate = drawn.flats.front().box;
            EXPECT_NEAR(MiddleXOf(plate), middle, 2.0f * Pixel);
            EXPECT_NEAR(plate.top, top, Pixel);
            EXPECT_NEAR(plate.Height(), static_cast<float>(LetterRows), Pixel);
            EXPECT_TRUE(IsInside(drawn.texts.front().box, plate, 2.0f * Pixel));
        };
        const float boxLeft = world->on.X(static_cast<float>(Left));
        const float top = world->on.Y(static_cast<float>(Top));
        Hud::WorldNamesView names;
        names.floor = {{.text = std::string(Text), .kind = Tooltips::FloorNameKind::Gold, .left = Left, .top = Top}};
        expectOn(Draw(*world, names), boxLeft + static_cast<float>(Letters * LetterWidth) / 2.0f, top);
        expectOn(Draw(*world, Hud::WorldTextsView{{{.text = std::string(Text), .x = Left, .y = Top}}}), boxLeft, top);
        const Render::CanvasTransform hud = Render::ScreenLayout::For(screen).Transform(Render::Canvas::HudTop);
        Hud::WorldNamesView monster;
        monster.monster = {.shown = true, .text = std::string(Text), .center = 320, .bold = false};
        expectOn(Draw(*world, monster), hud.X(320.0f), hud.Y(10.0f));
    }
}

// A name without a text has no plate.
TEST_F(ExampleWorldTest, AnEmptyLabelDrawsNothing)
{
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->labels, nullptr);
    Hud::WorldNamesView names;
    names.monster = {.shown = true, .text = "", .center = 320, .bold = false};
    static_cast<void>(Draw(*world, names));
    EXPECT_TRUE(world->documents.list.Commands().empty());
}

TEST_F(ExampleWorldTest, EachFloorKindHasAColorOfItsOwn)
{
    constexpr float LeastApart = 0.15f;
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->labels, nullptr);
    const Hud::WorldNamesView view = OneOfEachFloorKind();
    const DrawnWindow drawn = Draw(*world, view);
    ASSERT_EQ(drawn.texts.size(), view.floor.size());
    for (std::size_t one = 0; one < drawn.texts.size(); ++one)
    {
        for (std::size_t other = one + 1; other < drawn.texts.size(); ++other)
            EXPECT_GT(glm::distance(drawn.texts[one].color, drawn.texts[other].color), LeastApart)
                << one << " and " << other;
    }
    // A set's item has a plate of its own too, as in the game.
    ASSERT_EQ(drawn.flats.size(), view.floor.size());
}

// A stone's bar covers the game's frame across, and its red is the part of its inside that is left.
TEST_F(ExampleWorldTest, ALifeBarShowsWhatIsLeft)
{
    constexpr float FrameWidth = 54.0f;
    constexpr float FrameHeight = 6.0f;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto world = Open(screen);
        ASSERT_NE(world->labels, nullptr);
        const auto fillAt = [&](int fill)
        {
            const DrawnWindow drawn = Draw(*world, Hud::LifeBarsView{{{.left = 100.0f, .top = 50.0f, .fill = fill}}});
            const Box trough = HullOf(drawn.flats);
            const Box frame{world->on.X(100.0f), world->on.Y(50.0f), world->on.X(100.0f + FrameWidth),
                            world->on.Y(50.0f + FrameHeight)};
            EXPECT_TRUE(IsInside(trough, frame, Pixel)) << ::testing::PrintToString(trough);
            EXPECT_NEAR(trough.left, frame.left, Pixel);
            EXPECT_NEAR(trough.right, frame.right, Pixel);
            return drawn.art.empty() ? 0.0f : drawn.art.front().box.Width() / (trough.Width() - 2.0f * Pixel);
        };
        EXPECT_NEAR(fillAt(50), 1.0f, 0.02f);
        EXPECT_NEAR(fillAt(20), 0.4f, 0.02f);
        EXPECT_NEAR(fillAt(0), 0.0f, 0.02f);
    }
}

// Alt with the floor full: the names that stay are the same meshes, also when the camera moves them.
TEST_F(ExampleWorldTest, TheFloorsNamesAreNotMadeAgain)
{
    const auto world = Open(FullHdScreen);
    ASSERT_NE(world->labels, nullptr);
    Hud::WorldNamesView view = OneOfEachFloorKind();
    const auto meshesOf = [&](const Hud::WorldNamesView& shown)
    {
        EXPECT_FALSE(Draw(*world, shown).texts.empty());
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : world->documents.list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    };
    const std::vector<Render::GuiMeshId> before = meshesOf(view);
    EXPECT_EQ(meshesOf(view), before);
    for (Tooltips::FloorNameView& name : view.floor)
        name.left += 2;
    EXPECT_EQ(meshesOf(view), before);
    view.floor.erase(view.floor.begin());
    EXPECT_EQ(meshesOf(view), std::vector<Render::GuiMeshId>(before.begin() + 2, before.end()));
}
} // namespace
} // namespace Client::GameGui
