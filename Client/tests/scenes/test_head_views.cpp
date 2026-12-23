#include "Chat/BubblesDrawing.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatBubbleDraw.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Kernel/ShopTitles.h"
#include "Kernel/WorldState.h"
#include "PersonalShop/ShopSignsDrawing.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/PackedColor.h"
#include "Social/PersonalShopTitles.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chat bubbles and the personal shops' signs filling plain views (chat Task 10): the ported drawing of the views is
// the HUD's own frame (test_hud_notices_record holds that one to data/heads/), and the fill keeps every write.
namespace
{
using Client::Chat::BubblesView;
using Client::Chat::BubbleView;
using Client::PersonalShop::ShopSignsView;
using Client::Tests::DrawnHud;
using Client::Tests::HudLayer;
using Client::Tests::HudScene;
using Client::Tests::HudState;
using Client::Tests::HudWorld;

// What the ports were handed in the last frame, and how many times each was asked.
struct Shown
{
    BubblesView bubbles;
    ShopSignsView signs;
    int bubbleShows = 0;
    int signShows = 0;
};

// Ports that keep the views and draw nothing.
void Keep(HudScene& scene, Shown& shown)
{
    scene.world.States().chat.bubblePorts.show = [&shown](const BubblesView& view)
    {
        shown.bubbles = view;
        ++shown.bubbleShows;
    };
    scene.shopSigns.show = [&shown](const ShopSignsView& view)
    {
        shown.signs = view;
        ++shown.signShows;
    };
}

// Ports that draw the views with the ported drawing.
void Draw(HudScene& scene)
{
    scene.world.States().chat.bubblePorts.show = [&scene](const BubblesView& view)
    { Client::Chat::DrawBubblesView(view, scene.sprites, scene.tap); };
    scene.shopSigns.show = [&scene](const ShopSignsView& view)
    { Client::PersonalShop::DrawShopSignsView(view, scene.tap); };
}

class HeadViewsTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    static HudState StateNamed(std::string_view name)
    {
        const auto states = Client::Tests::HeadStates();
        const auto state = std::ranges::find(states, name, &HudState::name);
        if (state == states.end())
        {
            ADD_FAILURE() << "no state " << name;
            return HudState{};
        }
        return *state;
    }

    Shown ShownBy(const HudState& state)
    {
        Shown shown;
        static_cast<void>(Client::Tests::DrawnHudState(state, Client::Tests::HudScreens[0], m_data,
                                                       [&shown](HudScene& scene) { Keep(scene, shown); }));
        return shown;
    }

    Shown ShownBy(std::string_view name)
    {
        return ShownBy(StateNamed(name));
    }

    BubbleView BubbleOf(std::string_view name)
    {
        return BubbleOf(StateNamed(name));
    }

    BubbleView BubbleOf(const HudState& state)
    {
        const Shown shown = ShownBy(state);
        if (shown.bubbles.bubbles.size() != 1)
        {
            ADD_FAILURE() << state.name << " shows " << shown.bubbles.bubbles.size() << " bubbles";
            return {};
        }
        return shown.bubbles.bubbles.front();
    }

    Client::Tables::GameData m_data;
};

TEST_F(HeadViewsTest, TheViewsHoldWhatTheHeadsDraw)
{
    const Shown one = ShownBy("bubble-one");
    EXPECT_GE(one.bubbleShows, 1);
    EXPECT_EQ(one.signShows, one.bubbleShows) << "both are shown in every frame";
    EXPECT_TRUE(one.signs.signs.empty());

    const BubbleView two = BubbleOf("bubble-two-lines");
    ASSERT_EQ(two.lines.size(), 3u);
    EXPECT_EQ(two.lines[0].text, "Zorzal");
    EXPECT_EQ(two.lines[0].prefixColumns, 0);
    EXPECT_FALSE(two.shop.has_value());
    EXPECT_FALSE(two.hovered);
    for (std::size_t at = 1; at < two.lines.size(); ++at)
        EXPECT_EQ(two.lines[at].top, two.lines[at - 1].top + two.lines[at - 1].rows) << at;

    const BubbleView alliance = BubbleOf("bubble-alliance");
    ASSERT_EQ(alliance.lines.size(), 4u);
    EXPECT_EQ(alliance.lines[0].text, "<Pajaros>");
    EXPECT_GT(alliance.lines[0].prefixColumns, 0);
    EXPECT_NE(alliance.lines[1].text.find("Aves"), std::string::npos);

    const BubbleView shop = BubbleOf("bubble-shop-title");
    ASSERT_TRUE(shop.shop.has_value());
    EXPECT_EQ(shop.shop->title, "Vendo armas");
    EXPECT_GT(shop.shop->headerWidth, 0);
    ASSERT_FALSE(shop.lines.empty());
    EXPECT_EQ(shop.lines[0].top, shop.shop->top + shop.shop->rows);

    const Shown signs = ShownBy("sign-two-lines");
    ASSERT_EQ(signs.signs.signs.size(), 1u);
    const auto& rows = signs.signs.signs[0].rows;
    ASSERT_EQ(rows.size(), 4u);
    EXPECT_EQ(rows[1].text, "Zorzal");
    EXPECT_TRUE(rows[0].bold);
    EXPECT_TRUE(rows[1].bold);
    EXPECT_FALSE(rows[2].bold);
    EXPECT_EQ(rows[1].left, rows[0].left + rows[0].width);
    EXPECT_FALSE(signs.signs.signs[0].chosen);
    // A hidden sign is not in the view.
    EXPECT_EQ(ShownBy("sign-hidden-still-pushes").signs.signs.size(), 1u);
    EXPECT_EQ(ShownBy("sign-pair-apart").signs.signs.size(), 2u);
    ASSERT_EQ(ShownBy("sign-chosen-blinking-on").signs.signs.size(), 1u);
    EXPECT_TRUE(ShownBy("sign-chosen-blinking-on").signs.signs[0].chosen);
}

// Ports that draw the views give the frame the HUD gives without them: the same quads, the same batch for the next
// piece, the same rand() and writes.
TEST_F(HeadViewsTest, TheSplitDrawsTheSameHeads)
{
    for (const HudState& state : Client::Tests::HeadStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const DrawnHud ported = Client::Tests::DrawnHudState(state, screen, m_data);
            const DrawnHud split = Client::Tests::DrawnHudState(state, screen, m_data, Draw);
            EXPECT_EQ(split.after, ported.after);
            EXPECT_EQ(split.in, ported.in);
            EXPECT_EQ(split.drawn.handOff, ported.drawn.handOff);
            Client::Tests::ExpectTheSameVertices(split.drawn.vertices, ported.drawn.vertices);
        }
    }
}

// The bubble's right click reads +0x278..+0x284, which the fill writes, as it does a sign's place (+0x48 and +0x4c; no
// click reads it, the sign's goes by the chosen target): with ports that draw nothing, the frame's line (without its
// texts) is the recording's, the pair that the overlap moved included.
TEST_F(HeadViewsTest, TheBoxesTheClicksReadAreWritten)
{
    const auto recorded =
        Client::Tests::ReadLines(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "after.txt");
    for (const HudState& state : Client::Tests::HeadStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            Shown shown;
            const DrawnHud kept =
                Client::Tests::DrawnHudState(state, screen, m_data, [&shown](HudScene& scene) { Keep(scene, shown); });
            const std::string start = std::format("{} {}x{} ", state.name, screen.width, screen.height);
            const auto line =
                std::ranges::find_if(recorded, [&start](const std::string& one) { return one.starts_with(start); });
            ASSERT_NE(line, recorded.end());
            const std::string before = line->substr(start.size());
            EXPECT_EQ(kept.after.substr(0, kept.after.find(" texts[")), before.substr(0, before.find(" texts[")));
        }
    }
}

// +0x64 and +0x370 name the kinds (call 13), each with one colour.
TEST_F(HeadViewsTest, TheKindsNameEveryColour)
{
    const std::array<std::string_view, 7> names{"npc",      "heroe",   "heroe-menor",  "comun",
                                                "aviso-pk", "asesino", "asesino-mayor"};
    for (std::size_t color = 0; color < names.size(); ++color)
    {
        const BubbleView bubble =
            BubbleOf(color == 0 ? std::string("bubble-one") : std::format("bubble-color-{}", color));
        ASSERT_FALSE(bubble.lines.empty()) << color;
        EXPECT_EQ(bubble.lines.front().textKind, names[color]) << color;
    }
    const std::array<std::pair<std::string_view, std::string_view>, 7> relations{{{"bubble-hero", "propio"},
                                                                                  {"bubble-alliance", "otro"},
                                                                                  {"bubble-relation-1", "aliado"},
                                                                                  {"bubble-relation-2", "rival"},
                                                                                  {"bubble-relation-4", "aliado"},
                                                                                  {"bubble-relation-8", "rival"},
                                                                                  {"bubble-same-guild", "aliado"}}};
    for (const auto& [state, kind] : relations)
    {
        const BubbleView bubble = BubbleOf(state);
        ASSERT_FALSE(bubble.lines.empty()) << state;
        EXPECT_EQ(bubble.lines.front().backgroundKind, kind) << state;
        EXPECT_EQ(bubble.lines.front().prefixKind, kind) << state;
    }

    std::set<std::uint32_t> texts;
    for (const std::string_view kind : names)
        texts.insert(Client::Render::BitsOf(Client::Chat::BubbleTextColor(kind)));
    texts.insert(Client::Render::BitsOf(Client::Chat::BubbleTextColor("linea")));
    texts.insert(Client::Render::BitsOf(Client::Chat::BubbleTextColor("apagada")));
    EXPECT_EQ(texts.size(), 9u);
    // "otro" (a relation) and "sin-gremio" (+0x65) are the original's same colour: two different things that decide.
    std::set<std::uint32_t> backgrounds;
    for (const std::string_view kind : {"propio", "aliado", "rival", "otro", "gremio", "otro-gremio"})
        backgrounds.insert(Client::Render::BitsOf(Client::Chat::BubbleBackgroundColor(kind)));
    EXPECT_EQ(backgrounds.size(), 6u);
    EXPECT_EQ(Client::Render::BitsOf(Client::Chat::BubbleBackgroundColor("sin-gremio")),
              Client::Render::BitsOf(Client::Chat::BubbleBackgroundColor("otro")));

    for (const int pk : {4, 5, 6})
    {
        const Shown shown = ShownBy(std::format("sign-pk-{}", pk));
        ASSERT_EQ(shown.signs.signs.size(), 1u) << pk;
        const auto& rows = shown.signs.signs[0].rows;
        ASSERT_GE(rows.size(), 3u) << pk;
        const std::string_view kind = names[static_cast<std::size_t>(pk)];
        EXPECT_EQ(rows[0].kind, kind);
        EXPECT_EQ(rows[1].kind, kind);
        EXPECT_EQ(rows[2].kind, "linea");
    }
    const Shown plain = ShownBy("sign-one");
    ASSERT_EQ(plain.signs.signs.size(), 1u);
    EXPECT_EQ(plain.signs.signs[0].rows[0].kind, "cabecera");
    EXPECT_EQ(plain.signs.signs[0].rows[1].kind, "nombre");
    for (const bool chosen : {false, true})
    {
        for (const std::uint8_t pk : std::array<std::uint8_t, 4>{0, 4, 5, 6})
        {
            const Client::Kernel::ShopSignColors colors = Client::Kernel::ShopSignColorsOf(pk, chosen);
            const auto header = Client::Kernel::ShopSignColorsOfKind(
                Client::Kernel::ShopSignKindOf(pk, Client::Kernel::SignHeaderKind), chosen);
            const auto name = Client::Kernel::ShopSignColorsOfKind(
                Client::Kernel::ShopSignKindOf(pk, Client::Kernel::SignNameKind), chosen);
            EXPECT_EQ(header.text, colors.header) << int{pk} << chosen;
            EXPECT_EQ(header.background, colors.background) << int{pk} << chosen;
            EXPECT_EQ(name.text, colors.name) << int{pk} << chosen;
            EXPECT_EQ(name.background, colors.background) << int{pk} << chosen;
        }
    }
}

// The same guild index gives the ally's colours, and without a guild both indices are 0xffff (06 § Texto): a kind of
// its own, since a skin that paints allies would paint strangers and NPCs.
TEST_F(HeadViewsTest, BothWithoutAGuildIsAKindOfItsOwn)
{
    HudState alone = StateNamed("bubble-one");
    alone.setUp = [made = alone.setUp](HudWorld& world)
    {
        made(world);
        world.world.Hero().word1f2 = 0xffff;
    };
    const BubbleView bubble = BubbleOf(alone);
    ASSERT_FALSE(bubble.lines.empty());
    EXPECT_EQ(bubble.lines.front().backgroundKind, "sin-gremio-ambos");
    EXPECT_EQ(bubble.lines.front().prefixKind, "sin-gremio-ambos");
    EXPECT_EQ(Client::Render::BitsOf(Client::Chat::BubbleBackgroundColor("sin-gremio-ambos")),
              Client::Render::BitsOf(Client::Chat::BubbleBackgroundColor("aliado")));
    EXPECT_EQ(Client::Render::BitsOf(Client::Chat::BubblePrefixColor("sin-gremio-ambos")),
              Client::Render::BitsOf(Client::Chat::BubblePrefixColor("aliado")));
}

// Where the box is and what the mouse does to it, and the said lines' background by +0x65.
TEST_F(HeadViewsTest, TheViewHoldsThePlaceTheHoverAndTheGuildByte)
{
    // As data/heads/quads.txt draws bubble-one on 1024 x 768.
    const BubbleView one = BubbleOf("bubble-one");
    EXPECT_EQ(one.left, 492);
    EXPECT_EQ(one.top, 326);
    EXPECT_EQ(one.width, 39);

    const BubbleView away = BubbleOf("bubble-hover-away");
    const BubbleView swap = BubbleOf("bubble-hover-swap");
    ASSERT_FALSE(away.lines.empty());
    ASSERT_FALSE(swap.lines.empty());
    EXPECT_FALSE(away.hovered);
    EXPECT_FALSE(away.lines.front().swapped);
    EXPECT_TRUE(swap.hovered);
    EXPECT_TRUE(swap.lines.front().swapped);
    EXPECT_FALSE(swap.lines.back().swapped) << "the said lines do not swap";

    const std::array<std::pair<std::uint8_t, std::string_view>, 3> bytes{
        {{std::uint8_t{0}, "sin-gremio"}, {std::uint8_t{1}, "gremio"}, {std::uint8_t{2}, "otro-gremio"}}};
    for (const auto& [byte, kind] : bytes)
    {
        HudState said = StateNamed("bubble-one");
        said.setUp = [made = said.setUp, byte](HudWorld& world)
        {
            made(world);
            // Hand-written: the guild byte (+0x65), which the bubble took from the owner's +0x374.
            for (auto& bubble : world.world.States().chat.bubbles)
                bubble.guildByte = byte;
        };
        const BubbleView bubble = BubbleOf(said);
        ASSERT_FALSE(bubble.lines.empty()) << kind;
        EXPECT_EQ(bubble.lines.back().backgroundKind, kind);
    }
}

// The bytes are Windows-1252: the views hold them in UTF-8.
TEST_F(HeadViewsTest, TextsComeComposedInUtf8)
{
    constexpr std::string_view Nandu = "\xC3\x91"
                                       "and\xC3\xBA";
    const BubbleView bubble = BubbleOf("bubble-nandu");
    ASSERT_GE(bubble.lines.size(), 2u);
    EXPECT_EQ(bubble.lines[0].text, Nandu);
    std::string said;
    for (std::size_t at = 1; at < bubble.lines.size(); ++at)
        said += bubble.lines[at].text;
    EXPECT_NE(said.find("\xC2\xBF"
                        "Vamos"),
              std::string::npos)
        << said;
    EXPECT_NE(said.find("ma\xC3\xB1"), std::string::npos) << said;

    HudState selling;
    selling.name = "sign-nandu";
    selling.layer = HudLayer::Signs;
    selling.setUp = [](HudWorld& world)
    {
        constexpr std::size_t Slot = 20;
        Client::Tests::MakeAHudTalker(world, Slot, Client::Tests::HudNandu, world.screen.width / 2,
                                      world.screen.height / 2);
        Client::Social::AddShopTitle(world.world, world.world.Actors()[Slot].key, Slot, Client::Tests::HudNandu);
    };
    const Shown shown = ShownBy(selling);
    ASSERT_EQ(shown.signs.signs.size(), 1u);
    ASSERT_EQ(shown.signs.signs[0].rows.size(), 3u);
    EXPECT_EQ(shown.signs.signs[0].rows[1].text, Nandu);
    EXPECT_EQ(shown.signs.signs[0].rows[2].text, Nandu);
}
} // namespace
