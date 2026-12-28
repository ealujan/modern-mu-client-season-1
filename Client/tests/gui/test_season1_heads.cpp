#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "Gui/GuiModel.h"
#include "Gui/SkinFiles.h"
#include "support/PortedBar.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HeadDocuments.h"
#include "support/HudNoticeScenes.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <memory>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <cstddef>
#include <vector>

// season1's globos.rml and carteles.rml draw what the ported drawing of the heads drew (chat Task 11): each recorded
// state's quads (data/heads/quads.txt), with their colours and blends.
namespace Client::GameGui
{
namespace
{
std::filesystem::path DataOf(const char* name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / name;
}

// The repository's skins with a rule after season1's own in globos.rcss: a skin that moves what stands in each head.
class MovedHeads final : public Gui::ISkinFiles
{
public:
    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> read = m_files.Read(path);
        if (read && path.ends_with("globos.rcss"))
            *read += "\n.globo { left: 5dp; top: 3dp; }\n.cartel { left: -4dp; top: 2dp; }\n";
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

// The fake letters, a bold one a column wider: a box's pixels tell its font.
class FontLetters final : public Render::Text::IGlyphRasterizer
{
public:
    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_letters.Measure(font, text);
    }

    void DrawInk(Render::Text::FontKind font, std::string_view text, int firstColumn,
                 Render::Text::InkMask ink) const override
    {
        m_letters.DrawInk(font, text, firstColumn, ink);
        if (Render::Text::IsBold(font))
            m_letters.DrawInk(font, text, firstColumn - 1, ink);
    }

private:
    Tests::FakeGlyphRasterizer m_letters;
};

Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
FontLettersFor(const Render::ScreenLayout& /*layout*/)
{
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<FontLetters>());
}

// Whether each box's letters are bold: its first letter inks a fourth column.
std::vector<bool> BoldnessOfTheBoxes(const Tests::HeadDocuments& heads)
{
    constexpr std::size_t RgbaBytes = 4;
    constexpr std::size_t FourthColumn = Tests::FakeGlyphRasterizer::InkWidth * RgbaBytes;
    std::vector<bool> bold;
    for (const Render::GuiDrawCommand& command : heads.documents.list.Commands())
    {
        const auto texture = command.texture ? heads.documents.store.Find(*command.texture) : std::nullopt;
        if (!texture || texture->texture.pixels.size() < FourthColumn + RgbaBytes)
        {
            ADD_FAILURE() << "a box without its texture";
            continue;
        }
        const auto first = texture->texture.pixels.begin();
        bold.push_back(std::equal(first, first + RgbaBytes, first + FourthColumn));
    }
    return bold;
}

Chat::BubbleLineView LineAt(int top, const char* text)
{
    return {.top = top,
            .text = text,
            .rows = 14,
            .textKind = "comun",
            .backgroundKind = "otro",
            .prefixColumns = 0,
            .prefixKind = "otro",
            .clampY = false,
            .swapped = false};
}

// A shop owner's bubble of two lines: its header two rows above its corner, as the game places it.
Chat::BubbleView ShopBubbleAt(int left, int top)
{
    Chat::BubbleView bubble{.left = left, .top = top, .width = 96, .shop = {}, .lines = {}, .hovered = false};
    bubble.shop = Chat::BubbleShopView{.top = top - 28,
                                       .header = "Tienda",
                                       .headerWidth = 36,
                                       .title = "Arcos",
                                       .rows = 14,
                                       .headerKind = "cabecera",
                                       .nameKind = "nombre",
                                       .chosen = false,
                                       .clampY = false};
    bubble.lines = {LineAt(top - 14, "Zorzal"), LineAt(top, "Hornero")};
    return bubble;
}

PersonalShop::ShopSignView SignAt(int left, int top)
{
    return {.rows = {{.left = left, .top = top, .width = 60, .rows = 14, .text = "Tienda", .kind = "cabecera"},
                     {.left = left + 6, .top = top + 14, .width = 48, .rows = 14, .text = "Zorzal", .kind = "nombre"}},
            .chosen = false};
}

std::size_t RecordsOf(Gui::GuiModel& model, std::string_view field)
{
    for (const Gui::GuiBinding& binding : model.Bindings())
    {
        if (binding.field != field)
            continue;
        if (const auto* list = std::get_if<Gui::GuiRecordList>(&binding.pointer))
            return list->records->size();
    }
    ADD_FAILURE() << "no record list " << field;
    return 0;
}

class Season1HeadsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::HeadArtSlots);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
};

TEST_F(Season1HeadsTest, EachLayerDrawsAsThePortedHeads)
{
    const std::vector<Tests::RecordedCase> quads = Tests::ReadRecordedCases(DataOf("quads.txt"));
    ASSERT_FALSE(quads.empty());
    std::size_t compared = 0;
    for (const Core::PixelSize screen : Tests::HudScreens)
    {
        Tests::HeadDocuments heads(screen);
        ASSERT_TRUE(heads.Opened());
        for (const Tests::HudState& state : Tests::HeadStates())
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            heads.Forget();
            static_cast<void>(Tests::DrawnHudState(state, screen, m_data, [this, &heads](Tests::HudScene& scene)
                                                   { heads.Install(scene, *m_art); }));
            const auto recorded = std::ranges::find_if(quads, [&](const Tests::RecordedCase& one)
                                                       { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(recorded, quads.end());
            Tests::ExpectTheSameVertices(heads.drawn, recorded->vertices);
            compared += recorded->vertices.size();
        }
    }
    EXPECT_GT(compared, 0u);
}

// Two characters without a guild take the ally's colours (the original's same guild), under the mouse too.
TEST_F(Season1HeadsTest, BothWithoutAGuildArePaintedAsAllies)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HeadDocuments heads(Screen);
    ASSERT_TRUE(heads.Opened());
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const auto drawnWith = [&](const char* kind, bool swapped)
    {
        Chat::BubblesView view;
        view.bubbles.push_back({.left = 10,
                                .top = 20,
                                .width = 60,
                                .shop = {},
                                .lines = {{.top = 20,
                                           .text = "Zorzal",
                                           .rows = 14,
                                           .textKind = "comun",
                                           .backgroundKind = kind,
                                           .prefixColumns = 30,
                                           .prefixKind = kind,
                                           .clampY = false,
                                           .swapped = swapped}},
                                .hovered = swapped});
        heads.windows->ShowTheBubbles(view, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheBubbles(on, heads.documents.list);
        return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
    };
    for (const bool swapped : {false, true})
    {
        SCOPED_TRACE(swapped ? "swapped" : "plain");
        const auto ally = drawnWith("aliado", swapped);
        ASSERT_FALSE(ally.empty());
        EXPECT_NE(drawnWith("otro-gremio", swapped), ally) << "the colours do not show";
        Tests::ExpectTheSameVertices(drawnWith("sin-gremio-ambos", swapped), ally);
    }
}

// The heads move in every frame the camera or their owner does, and a change of the list the boxes are made from runs
// every one of their documents' expressions again: the places are a list of their own, which moving alone marks.
TEST_F(Season1HeadsTest, MovingTheHeadsMarksOnlyTheirPlaces)
{
    Chat::BubblesView bubbles;
    bubbles.bubbles = {ShopBubbleAt(10, 40)};
    BubblesModel model;
    model.Fill(bubbles, Render::ReferenceScreen);
    static_cast<void>(model.Model().TakeChanged());
    bubbles.bubbles = {ShopBubbleAt(13, 42)};
    model.Fill(bubbles, Render::ReferenceScreen);
    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"places"});
    bubbles.bubbles.back().lines.back().text = "Calandria";
    model.Fill(bubbles, Render::ReferenceScreen);
    EXPECT_EQ(model.Model().TakeChanged(), std::vector<std::string>{"bubbles"});

    PersonalShop::ShopSignsView signs;
    signs.signs = {SignAt(10, 20)};
    ShopSignsModel signModel;
    const Render::Color ink{};
    signModel.Fill(signs, ink, Render::BlendMode::Alpha);
    static_cast<void>(signModel.Model().TakeChanged());
    signs.signs = {SignAt(13, 22)};
    signModel.Fill(signs, ink, Render::BlendMode::Alpha);
    EXPECT_EQ(signModel.Model().TakeChanged(), std::vector<std::string>{"places"});
}

// A moving head changes two numbers, however many boxes it has.
TEST_F(Season1HeadsTest, ThereIsOnePlaceForEachHead)
{
    Chat::BubblesView bubbles;
    bubbles.bubbles = {ShopBubbleAt(10, 40), ShopBubbleAt(200, 40)};
    BubblesModel model;
    model.Fill(bubbles, Render::ReferenceScreen);
    EXPECT_EQ(RecordsOf(model.Model(), "places"), 2u);

    PersonalShop::ShopSignsView signs;
    signs.signs = {SignAt(10, 20), SignAt(200, 20), SignAt(400, 20)};
    ShopSignsModel signModel;
    signModel.Fill(signs, Render::Color{}, Render::BlendMode::Alpha);
    EXPECT_EQ(RecordsOf(signModel.Model(), "places"), 3u);
}

// A skin moves a whole bubble or a whole sign with one rule: every box of it goes along.
TEST_F(Season1HeadsTest, ASkinMovesAWholeHead)
{
    constexpr Core::PixelSize Screen{1024, 768};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const auto drawnBy = [&](Tests::HeadDocuments& heads, int left, int top, int signLeft, int signTop)
    {
        heads.windows->ShowTheBubbles({.bubbles = {ShopBubbleAt(left, top)}}, on);
        heads.windows->ShowTheSigns({.signs = {SignAt(signLeft, signTop)}}, Render::Color{}, Render::BlendMode::Alpha,
                                    on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheBubbles(on, heads.documents.list);
        heads.windows->DrawTheSigns(on, heads.documents.list);
        return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
    };
    std::vector<Tests::DrawnVertex> expected;
    {
        Tests::HeadDocuments season1(Screen);
        ASSERT_TRUE(season1.Opened());
        expected = drawnBy(season1, 105, 103, 296, 302);
        ASSERT_FALSE(expected.empty());
    }
    const MovedHeads skin;
    Tests::HeadDocuments moved(Screen, &skin);
    ASSERT_TRUE(moved.Opened());
    Tests::ExpectTheSameVertices(drawnBy(moved, 100, 100, 300, 300), expected);
}

// A box stands at its head's place plus its own, both whole: the same pixel as a box that is its own head's corner, at
// any size of the interface.
TEST_F(Season1HeadsTest, ABoxStandsAtTheSumOfItsPlaces)
{
    for (const int percent : {75, 100, 150})
    {
        for (const Core::PixelSize screen : Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} % on {} x {}", percent, screen.width, screen.height));
            const Tests::ScopedInterfaceScale scale(percent);
            const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Projected);
            Tests::HeadDocuments heads(screen);
            ASSERT_TRUE(heads.Opened());
            const auto drawnWith = [&](const Chat::BubblesView& view)
            {
                heads.windows->ShowTheBubbles(view, on);
                heads.documents.list.ClearCommands();
                heads.windows->DrawTheBubbles(on, heads.documents.list);
                return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
            };
            // Each box its own bubble, with the box at the corner.
            Chat::BubblesView apart;
            for (const auto& [top, text] : {std::pair{287, "Zorzal"}, std::pair{301, "Hornero"}})
                apart.bubbles.push_back(
                    {.left = 333, .top = top, .width = 61, .shop = {}, .lines = {LineAt(top, text)}});
            Chat::BubblesView together;
            together.bubbles.push_back({.left = 333,
                                        .top = 301,
                                        .width = 61,
                                        .shop = {},
                                        .lines = {LineAt(287, "Zorzal"), LineAt(301, "Hornero")}});
            const auto expected = drawnWith(apart);
            ASSERT_FALSE(expected.empty());
            Tests::ExpectTheSameVertices(drawnWith(together), expected);
        }
    }
}

// A box moves, and one bubble goes and comes back: the document draws what a new one draws.
TEST_F(Season1HeadsTest, AMovedHeadIsDrawnAtItsNewPlace)
{
    constexpr Core::PixelSize Screen{1024, 768};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const auto viewOf = [](int count, int left)
    {
        Chat::BubblesView view;
        for (int at = 0; at < count; ++at)
            view.bubbles.push_back(ShopBubbleAt(left, 60 + 80 * at));
        // The first one says nothing: fewer boxes in the same head.
        if (count == 1)
            view.bubbles.front().lines.pop_back();
        return view;
    };
    const auto drawnBy = [&](Tests::HeadDocuments& heads, const Chat::BubblesView& view)
    {
        heads.windows->ShowTheBubbles(view, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheBubbles(on, heads.documents.list);
        return Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
    };
    const std::array<std::pair<int, int>, 4> played{{{2, 10}, {2, 200}, {1, 90}, {2, 90}}};
    // What a new document draws of each, one host at a time (RmlUi has one state per process).
    std::vector<std::vector<Tests::DrawnVertex>> expected;
    for (const auto& [count, left] : played)
    {
        Tests::HeadDocuments fresh(Screen);
        ASSERT_TRUE(fresh.Opened());
        expected.push_back(drawnBy(fresh, viewOf(count, left)));
        ASSERT_FALSE(expected.back().empty());
    }
    Tests::HeadDocuments kept(Screen);
    ASSERT_TRUE(kept.Opened());
    const std::size_t logged = kept.documents.sink.lines.size();
    for (std::size_t at = 0; at < played.size(); ++at)
    {
        SCOPED_TRACE(std::format("{} at {}", played[at].first, played[at].second));
        Tests::ExpectTheSameVertices(drawnBy(kept, viewOf(played[at].first, played[at].second)), expected[at]);
    }
    for (std::size_t line = logged; line < kept.documents.sink.lines.size(); ++line)
        ADD_FAILURE() << "logged: " << kept.documents.sink.lines[line];
}

// The signs draw in the colour and the blend the frame reaches them with: after the macro's gauge, with no bubble, the
// blend is off. The colour here is not white, which the recorded state with a sign after the macro (sign-with-macro)
// does not tell apart.
TEST_F(Season1HeadsTest, TheSignsTakeTheBatchsBlendAndColour)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HeadDocuments heads(Screen);
    ASSERT_TRUE(heads.Opened());
    PersonalShop::ShopSignsView view;
    view.signs.push_back(
        {.rows = {{.left = 10, .top = 20, .width = 60, .rows = 14, .text = "Arcos", .bold = false, .kind = "linea"}},
         .chosen = false});
    const Render::Color ink{.red = 0.0f, .green = 0.5f, .blue = 0.25f, .alpha = 1.0f};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    const std::vector<std::pair<Render::BlendMode, Render::GuiBlend>> blends{
        {Render::BlendMode::Opaque, Render::GuiBlend::Opaque}, {Render::BlendMode::Alpha, Render::GuiBlend::Alpha}};
    for (const auto& [blend, drawnAs] : blends)
    {
        heads.windows->ShowTheSigns(view, ink, blend, on);
        heads.documents.list.ClearCommands();
        heads.windows->DrawTheSigns(on, heads.documents.list);
        const auto drawn = Tests::GuiVertices(heads.documents.list, heads.documents.store, *m_art);
        ASSERT_FALSE(drawn.empty());
        for (const Tests::DrawnVertex& vertex : drawn)
        {
            EXPECT_EQ(vertex.blend, drawnAs);
            EXPECT_EQ(vertex.color, (std::array<std::uint32_t, 4>{std::bit_cast<std::uint32_t>(ink.red),
                                                                  std::bit_cast<std::uint32_t>(ink.green),
                                                                  std::bit_cast<std::uint32_t>(ink.blue),
                                                                  std::bit_cast<std::uint32_t>(ink.alpha)}));
        }
    }
}
// A shop's header and title and a sign's bold row are bold; a said line and a sign's other rows are not.
TEST_F(Season1HeadsTest, EachBoxIsWrittenInItsFont)
{
    constexpr Core::PixelSize Screen{1024, 768};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
    Tests::HeadDocuments heads(Screen, nullptr, FontLettersFor);
    ASSERT_TRUE(heads.Opened());

    heads.windows->ShowTheBubbles({.bubbles = {ShopBubbleAt(10, 60)}}, on);
    heads.documents.list.ClearCommands();
    heads.windows->DrawTheBubbles(on, heads.documents.list);
    EXPECT_EQ(BoldnessOfTheBoxes(heads), (std::vector<bool>{true, true, false, false}));

    PersonalShop::ShopSignsView signs;
    signs.signs.push_back(
        {.rows = {{.left = 10, .top = 20, .width = 60, .rows = 14, .text = "Tienda", .bold = true, .kind = "cabecera"},
                  {.left = 10, .top = 34, .width = 60, .rows = 14, .text = "Arcos", .bold = false, .kind = "linea"}},
         .chosen = false});
    heads.windows->ShowTheSigns(signs, Render::Color{}, Render::BlendMode::Alpha, on);
    heads.documents.list.ClearCommands();
    heads.windows->DrawTheSigns(on, heads.documents.list);
    EXPECT_EQ(BoldnessOfTheBoxes(heads), (std::vector<bool>{true, false}));
}

// ---- the colours ------------------------------------------------------------------------------------------------

// A colour as the game packs it (0xAABBGGRR) by the word the document gets.
struct Named
{
    const char* kind;
    std::uint32_t color;
};

// 0x556600..0x556650 by the speaker's colour, and 0x5567ff..0x556cd2's two lines.
constexpr std::array<Named, 9> TextColours{{{"npc", 0xfff0ff96},
                                            {"heroe", 0xffff7864},
                                            {"heroe-menor", 0xffffb48c},
                                            {"comun", 0xffffdcc8},
                                            {"aviso-pk", 0xff3c96ff},
                                            {"asesino", 0xff1e50ff},
                                            {"asesino-mayor", 0xff0000ff},
                                            {"linea", 0xffc8dce6},
                                            {"apagada", 0x80c8dce6}}};
// 0x55666a, 0x5132a0 and 0x5569ec.
constexpr std::array<Named, 8> BackgroundColours{{{"propio", 0x9600643c},
                                                  {"aliado", 0x96503214},
                                                  {"sin-gremio-ambos", 0x96503214},
                                                  {"rival", 0x96000000},
                                                  {"otro", 0x96321e0a},
                                                  {"sin-gremio", 0x96321e0a},
                                                  {"gremio", 0x9600321e},
                                                  {"otro-gremio", 0x96000032}}};
// 0x513270: the guild's and the post's, by the relation.
constexpr std::array<Named, 5> PrefixColours{{{"propio", 0xff00ffc8},
                                              {"aliado", 0xff00ffc8},
                                              {"sin-gremio-ambos", 0xff00ffc8},
                                              {"rival", 0xff001eff},
                                              {"otro", 0xffffe6e6}}};

// 0x452a2f..0x452b02: the sign's texts and background by its word, plain and chosen.
struct ShopColour
{
    const char* kind;
    std::uint32_t text;
    std::uint32_t chosenText;
    std::uint32_t background;
    std::uint32_t chosenBackground;
};

constexpr std::array<ShopColour, 5> ShopColours{{{"cabecera", 0xff0096fa, 0xff29396c, 0x8029396c, 0x800096fa},
                                                 {"nombre", 0xff00e6e6, 0xffffe6e6, 0x8029396c, 0x800096fa},
                                                 {"aviso-pk", 0xff00b4e6, 0xff00b4e6, 0x8029396c, 0x80527ab6},
                                                 {"asesino", 0xff006ee6, 0xff006ee6, 0x8029396c, 0x80527ab6},
                                                 {"asesino-mayor", 0xff0014f0, 0xff0014f0, 0x8029396c, 0x80527ab6}}};
// A line under a shop's title (the signs only).
constexpr ShopColour SignLine{"linea", 0xffffffff, 0xffffffff, 0xc829396c, 0xc829396c};

// A box's colours as drawn: the fake letters ink the first 3 of each 6 columns of the top rows.
struct BoxColours
{
    std::uint32_t prefix = 0;
    std::uint32_t text = 0;
    std::uint32_t background = 0;

    friend bool operator==(const BoxColours&, const BoxColours&) = default;
};

constexpr int PrefixColumns = 12;

std::vector<BoxColours> ColoursOfTheBoxes(const Tests::HeadDocuments& heads)
{
    std::vector<BoxColours> boxes;
    for (const Render::GuiDrawCommand& command : heads.documents.list.Commands())
    {
        const auto texture = command.texture ? heads.documents.store.Find(*command.texture) : std::nullopt;
        if (!texture)
        {
            ADD_FAILURE() << "a box without its texture";
            continue;
        }
        const auto at = [&texture](int column)
        {
            const std::size_t first = 4 * static_cast<std::size_t>(column);
            std::uint32_t color = 0;
            for (std::size_t byte = 0; byte < 4; ++byte)
                color |= static_cast<std::uint32_t>(texture->texture.pixels.at(first + byte)) << (8 * byte);
            return color;
        };
        boxes.push_back({.prefix = at(0), .text = at(PrefixColumns), .background = at(3)});
    }
    return boxes;
}

class Season1HeadColoursTest : public Season1HeadsTest
{
protected:
    static constexpr Core::PixelSize Screen{1024, 768};

    std::vector<BoxColours> Drawn(const Chat::BubblesView& view)
    {
        m_heads->windows->ShowTheBubbles(view, m_on);
        m_heads->documents.list.ClearCommands();
        m_heads->windows->DrawTheBubbles(m_on, m_heads->documents.list);
        return ColoursOfTheBoxes(*m_heads);
    }

    void SetUp() override
    {
        Season1HeadsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        m_heads.emplace(Screen);
        ASSERT_TRUE(m_heads->Opened());
    }

    std::optional<Tests::HeadDocuments> m_heads;
    Render::CanvasTransform m_on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::Projected);
};

// Every word a said line gets, under the mouse or not: under it the text and the background change places, and the
// prefix keeps its colour. No recorded state has most of these.
TEST_F(Season1HeadColoursTest, ALinesColoursAreThePortedOnes)
{
    std::size_t at = 0;
    for (const Named& text : TextColours)
    {
        for (const Named& background : BackgroundColours)
        {
            for (const bool swapped : {false, true})
            {
                const Named& prefix = PrefixColours[at++ % PrefixColours.size()];
                SCOPED_TRACE(std::format("{} on {}, {} {}", text.kind, background.kind, prefix.kind, swapped));
                Chat::BubblesView view;
                view.bubbles.push_back(
                    {.left = 10, .top = 20, .width = 60, .shop = {}, .lines = {}, .hovered = swapped});
                view.bubbles.back().lines.push_back({.top = 20,
                                                     .text = "Zorzal",
                                                     .rows = 14,
                                                     .textKind = text.kind,
                                                     .backgroundKind = background.kind,
                                                     .prefixColumns = PrefixColumns,
                                                     .prefixKind = prefix.kind,
                                                     .clampY = false,
                                                     .swapped = swapped});
                const BoxColours expected{.prefix = prefix.color,
                                          .text = swapped ? background.color : text.color,
                                          .background = swapped ? text.color : background.color};
                EXPECT_EQ(Drawn(view), std::vector<BoxColours>{expected});
            }
        }
    }
}

// A shop owner's header and title, by the owner's PK and whether his sign is chosen.
TEST_F(Season1HeadColoursTest, AShopBubblesColoursAreThePortedOnes)
{
    // The header's word and the title's for a plain owner, and for PK 4, 5 and 6 one word for both.
    const std::array<std::pair<std::size_t, std::size_t>, 4> owners{{{0, 1}, {2, 2}, {3, 3}, {4, 4}}};
    for (const auto& [headerAt, nameAt] : owners)
    {
        for (const bool chosen : {false, true})
        {
            const ShopColour& header = ShopColours[headerAt];
            const ShopColour& name = ShopColours[nameAt];
            SCOPED_TRACE(std::format("{} {} {}", header.kind, name.kind, chosen));
            Chat::BubblesView view;
            view.bubbles.push_back({.left = 10, .top = 20, .width = 96, .shop = {}, .lines = {}, .hovered = false});
            view.bubbles.back().shop = Chat::BubbleShopView{.top = 20,
                                                            .header = "Tienda",
                                                            .headerWidth = 36,
                                                            .title = "Zorzal",
                                                            .rows = 14,
                                                            .headerKind = header.kind,
                                                            .nameKind = name.kind,
                                                            .chosen = chosen,
                                                            .clampY = false};
            const std::vector<BoxColours> drawn = Drawn(view);
            ASSERT_EQ(drawn.size(), 2u);
            // The header is all prefix.
            EXPECT_EQ(drawn[0].prefix, chosen ? header.chosenText : header.text);
            EXPECT_EQ(drawn[0].background, chosen ? name.chosenBackground : name.background);
            // The title has none.
            EXPECT_EQ(drawn[1].prefix, chosen ? name.chosenText : name.text);
            EXPECT_EQ(drawn[1].text, chosen ? name.chosenText : name.text);
            EXPECT_EQ(drawn[1].background, chosen ? name.chosenBackground : name.background);
        }
    }
}

// Someone speaks and then opens a shop: the bubble is narrower than text 1104, and the title has no column left. The
// ported drawing drew nothing of it, silently; so do the documents (Q-C978).
TEST_F(Season1HeadColoursTest, ATitleWithoutWidthIsNotDrawnNorWarnedAbout)
{
    Chat::BubblesView view;
    view.bubbles.push_back({.left = 10, .top = 20, .width = 24, .shop = {}, .lines = {}, .hovered = false});
    view.bubbles.back().shop = Chat::BubbleShopView{.top = 20,
                                                    .header = "Tienda",
                                                    .headerWidth = 36,
                                                    .title = "Zorzal",
                                                    .rows = 14,
                                                    .headerKind = "cabecera",
                                                    .nameKind = "nombre",
                                                    .chosen = false,
                                                    .clampY = false};
    const std::size_t logged = m_heads->documents.sink.lines.size();

    EXPECT_EQ(Drawn(view).size(), 1u) << "the header alone";
    for (std::size_t at = logged; at < m_heads->documents.sink.lines.size(); ++at)
        ADD_FAILURE() << "logged: " << m_heads->documents.sink.lines[at];
}

// Every word of a sign's row, chosen or not.
TEST_F(Season1HeadColoursTest, ASignsColoursAreThePortedOnes)
{
    std::vector<ShopColour> kinds(ShopColours.begin(), ShopColours.end());
    kinds.push_back(SignLine);
    for (const ShopColour& kind : kinds)
    {
        for (const bool chosen : {false, true})
        {
            SCOPED_TRACE(std::format("{} {}", kind.kind, chosen));
            PersonalShop::ShopSignsView view;
            view.signs.push_back(
                {.rows = {{.left = 10, .top = 20, .width = 60, .rows = 14, .text = "Zorzal", .kind = kind.kind}},
                 .chosen = chosen});
            m_heads->windows->ShowTheSigns(view, Render::Color{}, Render::BlendMode::Alpha, m_on);
            m_heads->documents.list.ClearCommands();
            m_heads->windows->DrawTheSigns(m_on, m_heads->documents.list);
            const std::uint32_t text = chosen ? kind.chosenText : kind.text;
            const BoxColours expected{
                .prefix = text, .text = text, .background = chosen ? kind.chosenBackground : kind.background};
            EXPECT_EQ(ColoursOfTheBoxes(*m_heads), std::vector<BoxColours>{expected});
        }
    }
}
} // namespace
} // namespace Client::GameGui
