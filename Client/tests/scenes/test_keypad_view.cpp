#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowState.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Warehouse/KeypadView.h"
#include "Warehouse/WarehouseKeypad.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/KeypadScenes.h"
#include "support/ShopScenes.h"
#include "Core/Windows1252BestFit.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <string_view>
#include <filesystem>

// The warehouse keypad's view (shop Task 13), over every state of its recording.
namespace
{
using Client::Kernel::KeypadLayout;
using Client::Tests::KeypadState;
using Client::Tests::ShopScene;
using Client::Warehouse::KeyLook;
using Client::Warehouse::KeypadView;

constexpr Client::Core::PixelSize Screen{1920, 1080};

struct Filled
{
    std::vector<KeypadView> views;
    std::string after;
    Client::Tests::BatchHandOff out{};
    std::size_t vertices = 0;
};

// The keypad drawn over `scene`, with a port that gives back `placed`.
[[nodiscard]] Filled FillOver(ShopScene& scene, std::optional<KeypadLayout> placed = {})
{
    Filled filled;
    const Client::Warehouse::KeypadPorts ports{.show = [&filled, &placed](const KeypadView& view)
                                               {
                                                   filled.views.push_back(view);
                                                   return placed;
                                               }};
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    const auto drawn = Client::Warehouse::DrawTheKeypad(context, scene.world.States().npcWindows, &ports);
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    filled.out = Client::Tests::HandOffOf(scene.sprites);
    filled.vertices = scene.sprites.Vertices().size();
    filled.after = Client::Tests::AfterOf(scene, "-");
    return filled;
}

[[nodiscard]] std::string HexOf(const std::string& utf8)
{
    std::string hex;
    for (const char byte : Client::Core::EncodeWindows1252Xp(utf8).value_or(std::string()))
        hex += std::format("{:02x}", static_cast<unsigned char>(byte));
    return hex;
}

// The view's texts in the order the keypad draws them, as after.txt writes them.
[[nodiscard]] std::string HexOfTheTexts(const KeypadView& view)
{
    std::string joined = HexOf(view.title) + "|" + HexOf(view.prompt);
    if (!view.stars.empty())
        joined += "|" + HexOf(view.stars);
    for (const Client::Warehouse::KeyView& key : view.keys)
    {
        if (!key.digit.empty())
            joined += "|" + HexOf(key.digit);
    }
    return joined;
}

[[nodiscard]] std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "teclado" / name;
}

// What the fill left and its texts, against the recorded draw of the state at the same size.
void ExpectTheRecordedDraw(const Filled& filled, const std::string& name)
{
    const std::string recorded = Client::Tests::RecordedAfterOf(DataOf("after.txt"), name, Screen);
    ASSERT_FALSE(recorded.empty()) << name;
    const std::string left = recorded.substr(0, recorded.find(" keypad="));
    EXPECT_EQ(Client::Tests::WithoutTheTexts(filled.after), Client::Tests::WithoutTheTexts(left)) << name;
    EXPECT_EQ(HexOfTheTexts(filled.views.front()), Client::Tests::DrawnTextsOf(recorded)) << name;
}

class KeypadViewTest : public Client::Tests::GoldenDataTest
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

    static void StartAsAFrame(ShopScene& scene)
    {
        scene.sprites.SetColor(Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    }

    // The scene with the keypad in mode 1 and `change` made to it.
    [[nodiscard]] static ShopScene& Opened(ShopScene& scene)
    {
        StartAsAFrame(scene);
        for (const KeypadState& state : Client::Tests::KeypadStates())
        {
            if (state.name == "teclado-modo-1")
                state.setUp(scene);
        }
        return scene;
    }

    Client::Tables::GameData m_data;
};

// The bar, the asterisks and the keys' looks, from the mode's digits and the mouse.
void ExpectTheBoxes(const ShopScene& scene, const KeypadView& view, const std::string& name)
{
    const std::int32_t mode = scene.world.GameUi().field78abb20;
    const bool personal = mode == 2 || mode == 3 || mode == 6;
    EXPECT_EQ(view.barLeft, personal ? 274.5f : 294.0f) << name;
    EXPECT_EQ(view.barWidth, personal ? 91.0f : 52.0f) << name;
    EXPECT_EQ(view.starsLeft, personal ? 281 : 298) << name;
    const auto on = [&scene](std::size_t key)
    {
        const Client::Kernel::LayoutBox& box = Client::Tests::KeyBoxes.at(key);
        return box.left <= scene.mouse.x && scene.mouse.x < box.left + box.width && box.top <= scene.mouse.y &&
               scene.mouse.y < box.top + box.height;
    };
    const bool held = scene.world.States().npcWindows.keypadPressed != 0;
    for (std::size_t key = 0; key < view.keys.size(); ++key)
    {
        const KeyLook expected = !on(key) ? KeyLook::Normal : (held ? KeyLook::Pressed : KeyLook::Hovered);
        EXPECT_EQ(view.keys.at(key).look, expected) << name << " " << key;
    }
    EXPECT_EQ(view.okHovered, on(Client::Tests::OkKey)) << name;
    EXPECT_EQ(view.cancelHovered, on(Client::Tests::CancelKey)) << name;
}

TEST_F(KeypadViewTest, EachStateFillsItsView)
{
    const auto handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    for (const KeypadState& state : Client::Tests::KeypadStates())
    {
        ShopScene scene(m_data, Screen);
        StartAsAFrame(scene);
        state.setUp(scene);
        const Filled filled = FillOver(scene);
        EXPECT_EQ(filled.vertices, 0U) << state.name << ": with a port the keypad draws nothing";
        const auto out = std::ranges::find_if(handOffs, [&state](const Client::Tests::RecordedCase& seam)
                                              { return seam.screen == Screen && seam.name == "out " + state.name; });
        ASSERT_NE(out, handOffs.end()) << state.name;
        EXPECT_EQ(filled.out, out->handOff) << state.name;
        if (state.name == "teclado-cerrado")
        {
            EXPECT_TRUE(filled.views.empty());
            continue;
        }
        ASSERT_EQ(filled.views.size(), 1U) << state.name;
        ExpectTheRecordedDraw(filled, state.name);
        ExpectTheBoxes(scene, filled.views.front(), state.name);
    }
}

TEST_F(KeypadViewTest, TheViewNeverHoldsTheTypedDigits)
{
    ShopScene scene(m_data, Screen);
    auto& typed = Opened(scene).world.WarehouseLock().typedNumber;
    std::ranges::copy(std::string_view("9876"), typed.begin());
    const Filled first = FillOver(scene);
    std::ranges::copy(std::string_view("1234"), typed.begin());
    const Filled second = FillOver(scene);
    ASSERT_EQ(first.views.size(), 1U);
    ASSERT_EQ(second.views.size(), 1U);
    EXPECT_EQ(first.views.front().stars, "****");
    EXPECT_EQ(first.views.front(), second.views.front());
}

TEST_F(KeypadViewTest, TheShuffledDigitsAreShownInTheirOrder)
{
    ShopScene scene(m_data, Screen);
    Opened(scene).world.WarehouseLock().keypad = {3, 1, 4, 0, 5, 9, 2, 6, 8, 7};
    const Filled filled = FillOver(scene);
    ASSERT_EQ(filled.views.size(), 1U);
    std::string shown;
    for (const Client::Warehouse::KeyView& key : filled.views.front().keys)
        shown += key.digit + ",";
    EXPECT_EQ(shown, "3,1,4,0,5,9,2,6,8,7,,");
}

TEST_F(KeypadViewTest, TheKeypadFillDrawsNoRandom)
{
    ShopScene scene(m_data, Screen);
    const auto before = Opened(scene).random.State();
    static_cast<void>(FillOver(scene));
    EXPECT_EQ(scene.random.State(), before);
}

TEST_F(KeypadViewTest, TheKeypadLeavesTheBigBoldFont)
{
    ShopScene scene(m_data, Screen);
    static_cast<void>(FillOver(Opened(scene)));
    EXPECT_EQ(scene.world.Hud().dcFont, Client::Warehouse::KeypadNumberFont);
    EXPECT_EQ(scene.world.Hud().textColors.text, Client::Warehouse::KeypadKeyColors.text);
    EXPECT_EQ(scene.world.Hud().textColors.background, Client::Warehouse::KeypadKeyColors.background);
}

TEST_F(KeypadViewTest, ThePortsLayoutIsKept)
{
    ShopScene scene(m_data, Screen);
    KeypadLayout moved;
    moved.ok = {1, 2, 70, 21};
    static_cast<void>(FillOver(Opened(scene), moved));
    EXPECT_EQ(scene.world.GameUi().npcLayouts.keypad, moved);
}

TEST_F(KeypadViewTest, TheFillConvertsItsTextsToUtf8)
{
    ShopScene scene(m_data, Screen);
    Opened(scene).ownTexts = Client::Tests::TextsWith(scene.data, {{690, "t\xEDtulo"}, {695, "cl\xE1ve"}});
    const Filled filled = FillOver(scene);
    ASSERT_EQ(filled.views.size(), 1U);
    EXPECT_EQ(filled.views.front().title, "título");
    EXPECT_EQ(filled.views.front().prompt, "cláve");
}
} // namespace
