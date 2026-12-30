#include "CastleSiege/SiegeView.h"
#include "Events/EventNoticeView.h"
#include "Hud/TradeView.h"
#include "Hud/GameHud.h"
#include "Hud/WorldSands.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/PersonalShopView.h"
#include <functional>
#include <map>

#include "Hud/BarView.h"
#include "Hud/FriendIconsPorts.h"
#include "Hud/MapBannerView.h"
#include "Hud/ModuleStates.h"
#include "PersonalShop/ShopSignsView.h"
#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/TextCodec.h"
#include "Crt/CrtRandom.h"
#include "Kernel/QueuedHealthBar.h"
#include "Maps/MapId.h"
#include "Maps/MapNames.h"
#include "Session/SessionContexts.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Protocol/Items/Inventory.h"
#include "Models/LogicalAccess.h"
#include "Render/BlendMode.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Chat/ChatBubbles.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventMapObject.h"
#include "Tables/GameData.h"
#include "Kernel/GameProjection.h"
#include "Items/HudItems.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/PoseBuffer.h"
#include "Render/ModelBatch.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Items/InventoryMoves.h"
#include "Items/In/ItemReplies.h"
#include "Hud/MapBanner.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "PetTrainer/TrainerViews.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleBattleState.h"
#include "Ui/ChatInput.h"
#include "Ui/GameText.h"
#include "Ui/LetterModel.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindows.h"
#include "Crt/OriginalFormat.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"
#include "Ui/TooltipView.h"
#include "Ui/CursorView.h"
#include "Warehouse/KeypadView.h"
#include "ChaosMix/ChaosBoxView.h"
#include "support/Fnv1a.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/KeptViews.h"
#include "support/OddBatch.h"
#include "support/DocumentBar.h"
#include "support/FakeModelLibraries.h"
#include "support/RecordedBytes.h"
#include "support/RecordingTextDrawer.h"
#include "support/ResetStates.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TableFiles.h"
#include "support/WindowPanels.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Ui/Dialogs.h"
#include "Ui/BarDragons.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameHudContext.h"
#include "Events/EventsState.h"
#include "Kernel/PersonalShopState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <initializer_list>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The game's HUD (0x5a7320), its overlays (0x5b0550) and the cursor (0x5ac2d0), CL8 milestone 2. The big test is frame
// 1 of Lorencia's GL trace (GLIntercept, 1024 × 768, lines 124230..126903, outside the repo): every 2D quad, with its
// texture, blending, color, top left corner and bottom right corner, as the trace prints them. The character state
// comes from what it draws: life 1421 of 31131 (the only one that gives the trace's orb), mana 10613 full, AG 17749
// full, experience with no progress, cell (143, 120), skill 0x2c, 653 life potions and 760 mana potions, a helper with
// the bar at 48 and the mouse at (356, 193).
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ItemState;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Models::SmallLogicalCloseRandoms;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x2468ace0u;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen1024{1024, 768};

// The base state: 19 own record closes (the arrows, the twelve notices, the bottom bar, the experience, the AG and the
// three of the main bar), the hero's two cells and nine queries of the trade (0x20) and of the NPC shop (0x10000): the
// notices, the windows, the 3D, the grids and the IsOpen(0) at the end.
constexpr int HudBaseDraws = 19 * OwnRecordCloseRandoms + 2 * SmallLogicalCloseRandoms + 9;
// The bar's skill: its Skill.bmd entry (60) at 0x5a5926 and in the two calls to 0x40ca20.
constexpr int SkillIconDraws = 3 * 60;

CrtRandom Advanced(CrtRandom random, int count)
{
    for (int i = 0; i < count; ++i)
        static_cast<void>(random.Next());
    return random;
}

Client::Tables::SkillTable SkillsForTheList()
{
    std::vector<std::byte> plain(Client::Tables::SkillTableSize);
    plain[9 * Client::Tables::SkillRecordSize + 0x31] = std::byte{1};
    plain[2 * Client::Tables::SkillRecordSize + 0x31] = std::byte{2};
    const auto encrypted = Client::Tests::EncryptRecords(std::move(plain), Client::Tables::SkillRecordSize);
    return Client::Tables::SkillTable(encrypted);
}

// A batch quad: its texture, the blending, the color of its vertices and the fan's corners 0 and 2 (top left and
// bottom right, in GL pixels with y up), with its first vertex in the batch; or one of the bar's documents' quads, read
// the same way (DocumentBar).
struct DrawnQuad
{
    std::optional<std::uint16_t> slot;
    BlendMode blend = BlendMode::Alpha;
    Color color{};
    SpriteVertex first{};
    SpriteVertex third{};
    std::size_t vertex = 0;
    bool fromDocuments = false;
};

// The batch's quads in order, without the text markers.
std::vector<DrawnQuad> QuadsOf(const SpriteBatch& sprites)
{
    std::vector<DrawnQuad> quads;
    const auto vertices = sprites.Vertices();
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        if (command.texture == Client::Tests::TextMarkerSlot)
            continue;
        for (std::size_t quad = 0; quad < command.vertexCount / 6; ++quad)
        {
            const std::size_t first = command.firstVertex + quad * 6;
            quads.push_back(
                DrawnQuad{.slot = command.texture ? std::optional<std::uint16_t>{command.texture->value} : std::nullopt,
                          .blend = command.blend,
                          .color = vertices[first].color,
                          .first = vertices[first],
                          .third = vertices[first + 2],
                          .vertex = first});
        }
    }
    return quads;
}

// A trace quad: the line of its glBegin, the MuRet slot of its texture (or none), the blending, the color and corners 0
// and 2 with their UVs.
struct TraceQuad
{
    int line = 0;
    std::optional<std::uint16_t> slot;
    BlendMode blend = BlendMode::Alpha;
    Color color{};
    std::array<float, 4> first{};
    std::array<float, 4> third{};
};

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Color Digits{1.0f, 0.95f, 0.75f, 1.0f};
constexpr Color Grey{0.6f, 0.6f, 0.6f, 1.0f};
constexpr std::optional<std::uint16_t> NoTexture{};
constexpr std::uint16_t DigitSlot = 1;

// The 2D quads of Lorencia's frame 1, without the helper's text (124259): the helper's bar (0x5a6af0), the bottom bar
// (0x5a9290), the experience, the AG, the orbs, the skill, the cells, the life, the mana, the slots (0x5a9630) and the
// two cursors (0x5ac2d0). GL textures 21, 18, 19, 20, 74, 22, 23, 879, 2 and 9 are the slots 0xe9, 0xe6, 0xe7, 0xe8,
// 0x101, 0xea, 0xeb, 0x12a, 1 and 2.
const std::vector<TraceQuad>& LorenciaFrameQuads()
{
    static const std::vector<TraceQuad> quads{
        {124272,
         NoTexture,
         BlendMode::Alpha,
         {0.0f, 0.0f, 0.0f, 0.5f},
         {921.600037f, 740.799988f},
         {1008.000061f, 731.200012f}},
        {124285,
         NoTexture,
         BlendMode::Additive,
         {0.0f, 0.2f, 0.2f, 1.0f},
         {920.0f, 742.400024f},
         {1006.400024f, 732.799988f}},
        {124292,
         NoTexture,
         BlendMode::Additive,
         {0.0f, 0.196078f, 0.196078f, 1.0f},
         {923.200012f, 739.200012f},
         {1003.200012f, 736.0f}},
        {124299,
         NoTexture,
         BlendMode::Additive,
         {0.0f, 0.784314f, 0.196078f, 1.0f},
         {923.200012f, 739.200012f},
         {1000.0f, 736.0f}},
        {124324,
         std::uint16_t{0xe9},
         BlendMode::Alpha,
         White,
         {0.0f, 148.799988f, 0.0f, 0.0f},
         {172.800003f, 76.799988f, 0.84375f, 0.703125f}},
        {124334,
         std::uint16_t{0xe9},
         BlendMode::Alpha,
         White,
         {851.200012f, 148.799988f, 0.84375f, 0.0f},
         {1024.0f, 76.799988f, 0.0f, 0.703125f}},
        {124348,
         std::uint16_t{0xe6},
         BlendMode::Opaque,
         White,
         {0.0f, 76.799988f, 0.0f, 0.0f},
         {409.600006f, -0.000015f, 1.0f, 0.75f}},
        {124359,
         std::uint16_t{0xe7},
         BlendMode::Opaque,
         White,
         {409.600006f, 76.799988f, 0.0f, 0.0f},
         {614.400024f, -0.000015f, 1.0f, 0.75f}},
        {124370,
         std::uint16_t{0xe8},
         BlendMode::Opaque,
         White,
         {614.400024f, 76.799988f, 0.0f, 0.0f},
         {1024.0f, -0.000015f, 1.0f, 0.75f}},
        {124388,
         NoTexture,
         BlendMode::Alpha,
         {0.92f, 0.8f, 0.34f, 1.0f},
         {353.600006f, 65.599976f},
         {353.600006f, 59.199974f}},
        {124398,
         DigitSlot,
         BlendMode::Alpha,
         {0.91f, 0.81f, 0.6f, 1.0f},
         {672.799988f, 73.599976f, 0.0f, 0.0f},
         {687.200012f, 57.599976f, 0.0625f, 0.5f}},
        {124418,
         std::uint16_t{0x101},
         BlendMode::Alpha,
         Digits,
         {881.600037f, 68.799988f, 0.0f, 0.0f},
         {905.600037f, 11.199986f, 0.9375f, 0.5625f}},
        {124429,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {877.600037f, 20.799988f, 0.0625f, 0.0f},
         {892.000061f, 4.799988f, 0.125f, 0.5f}},
        {124439,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {887.679993f, 20.799988f, 0.4375f, 0.0f},
         {902.080017f, 4.799988f, 0.5f, 0.5f}},
        {124449,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {897.759949f, 20.799988f, 0.4375f, 0.0f},
         {912.159973f, 4.799988f, 0.5f, 0.5f}},
        {124459,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {907.839966f, 20.799988f, 0.25f, 0.0f},
         {922.239990f, 4.799988f, 0.3125f, 0.5f}},
        {124469,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {917.919922f, 20.799988f, 0.5625f, 0.0f},
         {932.319946f, 4.799988f, 0.625f, 0.5f}},
        {126601,
         std::uint16_t{0xea},
         BlendMode::Alpha,
         White,
         {155.199997f, 3.505554f, 0.0f, 0.715766f},
         {240.0f, -72.149223f, 0.828125f, 1.465766f}},
        {126612,
         std::uint16_t{0xeb},
         BlendMode::Alpha,
         White,
         {782.400024f, 76.799988f, 0.0f, 0.0f},
         {867.200012f, -0.000015f, 0.828125f, 0.75f}},
        {126625,
         std::uint16_t{0x12a},
         BlendMode::Alpha,
         {1.0f, 0.5f, 0.5f, 1.0f},
         {486.399994f, 57.599976f, 0.375f, 0.703125f},
         {537.599976f, -0.000027f, 0.5f, 0.839844f}},
        {126637,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {19.200001f, 28.799988f, 0.0625f, 0.0f},
         {32.0f, 14.399987f, 0.125f, 0.5f}},
        {126647,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {28.160002f, 28.799988f, 0.25f, 0.0f},
         {40.960003f, 14.399987f, 0.3125f, 0.5f}},
        {126657,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {37.120003f, 28.799988f, 0.1875f, 0.0f},
         {49.920002f, 14.399987f, 0.25f, 0.5f}},
        {126667,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {57.600002f, 28.799988f, 0.0625f, 0.0f},
         {70.400002f, 14.399987f, 0.125f, 0.5f}},
        {126677,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {66.559998f, 28.799988f, 0.125f, 0.0f},
         {79.360001f, 14.399987f, 0.1875f, 0.5f}},
        {126687,
         DigitSlot,
         BlendMode::Alpha,
         Grey,
         {75.519997f, 28.799988f, 0.0f, 0.0f},
         {88.320000f, 14.399987f, 0.0625f, 0.5f}},
        {126698,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {131.199997f, 20.799988f, 0.0625f, 0.0f},
         {145.599991f, 4.799988f, 0.125f, 0.5f}},
        {126708,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {141.280014f, 20.799988f, 0.25f, 0.0f},
         {155.680008f, 4.799988f, 0.3125f, 0.5f}},
        {126718,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {151.360016f, 20.799988f, 0.125f, 0.0f},
         {165.760010f, 4.799988f, 0.1875f, 0.5f}},
        {126728,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {161.440018f, 20.799988f, 0.0625f, 0.0f},
         {175.840012f, 4.799988f, 0.125f, 0.5f}},
        {126738,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {828.0f, 20.799988f, 0.0625f, 0.0f},
         {842.400024f, 4.799988f, 0.125f, 0.5f}},
        {126748,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {838.080017f, 20.799988f, 0.0f, 0.0f},
         {852.480042f, 4.799988f, 0.0625f, 0.5f}},
        {126758,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {848.159973f, 20.799988f, 0.375f, 0.0f},
         {862.559998f, 4.799988f, 0.4375f, 0.5f}},
        {126768,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {858.239929f, 20.799988f, 0.0625f, 0.0f},
         {872.639954f, 4.799988f, 0.125f, 0.5f}},
        {126778,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {868.319946f, 20.799988f, 0.1875f, 0.0f},
         {882.719971f, 4.799988f, 0.25f, 0.5f}},
        {126788,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {340.0f, 52.799988f, 0.375f, 0.0f},
         {354.399994f, 36.799988f, 0.4375f, 0.5f}},
        {126798,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {350.080017f, 52.799988f, 0.3125f, 0.0f},
         {364.480011f, 36.799988f, 0.375f, 0.5f}},
        {126808,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {360.160004f, 52.799988f, 0.1875f, 0.0f},
         {374.559998f, 36.799988f, 0.25f, 0.5f}},
        {126818,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {389.600006f, 52.799988f, 0.4375f, 0.0f},
         {404.0f, 36.799988f, 0.5f, 0.5f}},
        {126828,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {399.680023f, 52.799988f, 0.375f, 0.0f},
         {414.080017f, 36.799988f, 0.4375f, 0.5f}},
        {126838,
         DigitSlot,
         BlendMode::Alpha,
         Digits,
         {409.760010f, 52.799988f, 0.0f, 0.0f},
         {424.160004f, 36.799988f, 0.0625f, 0.5f}},
        {126875,
         std::uint16_t{2},
         BlendMode::Alpha,
         White,
         {566.400024f, 462.399994f, 0.0f, 0.0f},
         {604.800049f, 424.0f, 1.0f, 1.0f}},
        {126886,
         std::uint16_t{2},
         BlendMode::Alpha,
         White,
         {566.400024f, 462.399994f, 0.0f, 0.0f},
         {604.800049f, 424.0f, 1.0f, 1.0f}},
    };
    return quads;
}

// The trace prints six decimals: half a millionth of rounding, and some margin.
constexpr float TraceTolerance = 2e-6f;
// The colors of 0x5a6af0 are bytes over 255, which the trace prints with six decimals.
constexpr float ColorTolerance = 1e-6f;
// The documents' quads: their y flipped back from the GUI's (a rounding of the screen's height) and their colors in
// bytes, half of one at most from the trace's floats.
constexpr float DocumentTolerance = 1e-4f;
constexpr float ByteTolerance = 0.5f / 255.0f + ColorTolerance;

void ExpectTheTraceQuad(const DrawnQuad& drawn, const TraceQuad& trace)
{
    SCOPED_TRACE(trace.line);
    const float color = drawn.fromDocuments ? ByteTolerance : ColorTolerance;
    const float position = drawn.fromDocuments ? DocumentTolerance : TraceTolerance;
    EXPECT_EQ(drawn.slot, trace.slot);
    EXPECT_EQ(drawn.blend, trace.blend);
    EXPECT_NEAR(drawn.color.red, trace.color.red, color);
    EXPECT_NEAR(drawn.color.green, trace.color.green, color);
    EXPECT_NEAR(drawn.color.blue, trace.color.blue, color);
    EXPECT_NEAR(drawn.color.alpha, trace.color.alpha, color);
    EXPECT_NEAR(drawn.first.x, trace.first[0], position);
    EXPECT_NEAR(drawn.first.y, trace.first[1], position);
    EXPECT_NEAR(drawn.third.x, trace.third[0], position);
    EXPECT_NEAR(drawn.third.y, trace.third[1], position);
    if (!trace.slot)
        return;
    EXPECT_NEAR(drawn.first.u, trace.first[2], TraceTolerance);
    EXPECT_NEAR(drawn.first.v, trace.first[3], TraceTolerance);
    EXPECT_NEAR(drawn.third.u, trace.third[2], TraceTolerance);
    EXPECT_NEAR(drawn.third.v, trace.third[3], TraceTolerance);
}

// A color as the documents' bytes.
std::array<long, 4> ColorBytes(const Color& color)
{
    const auto byte = [](float channel) { return std::lround(channel * 255.0f); };
    return {byte(color.red), byte(color.green), byte(color.blue), byte(color.alpha)};
}

DrawnQuad DrawnByTheDocuments(const Client::Tests::DocumentQuad& quad)
{
    return DrawnQuad{.slot = quad.slot,
                     .blend = quad.blend,
                     .color = quad.vertices[0].color,
                     .first = quad.vertices[0],
                     .third = quad.vertices[2],
                     .fromDocuments = true};
}

class GameHudTest : public Client::Tests::GoldenDataTest
{
protected:
    Client::Hud::HeroNoticesPorts notices;
    Client::PersonalShop::ShopSignsPorts shopSigns;
    Client::Chat::BubblesView shownBubbles;
    Client::PersonalShop::ShopSignsView shownSigns;
    bool keepNoticesPort = false;
    std::map<Client::Hud::HeroNoticeLayer, Client::Hud::HeroNoticesView> shownNotices;
    // What the event object's notices showed on the last frame, with the text colors at that moment.
    std::optional<Client::Events::CountdownView> shownCountdown;
    std::optional<Client::Events::CastlePointsView> shownPoints;
    Client::Render::Text::TextColors countdownColors{};
    Client::Events::NoticePorts eventNoticePorts{
        .show = [this](Client::Events::NoticeLayer, const Client::Events::NoticeViews& views)
        {
            if (views.countdown != nullptr)
            {
                shownCountdown = *views.countdown;
                countdownColors = world.Hud().textColors;
            }
            if (views.points != nullptr)
                shownPoints = *views.points;
        }};

    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        data = std::move(loaded).Value();
        // As world entry leaves it.
        world.OwnCharacter().ClearEquipmentForEntry();
        Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        // The base capture already received F3 30 with no keys: FF in the five banks, not the .bss from before the
        // login.
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        sprites.Begin(Screen640);
        documents.emplace(m_dataRoot, sprites, mouse);
        ASSERT_FALSE(HasFailure());
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(world, random, sound, sprites, text);
        context.projection = projection;
        context.texts = &*data.text;
        context.items = &data.items->table;
        context.skills = &*data.skills;
        context.worldClock = worldClock;
        context.tickCount = tickCount;
        context.mouse = mouse;
        context.leftDown = leftDown;
        context.controlDown = controlDown;
        context.uiItems = uiItems;
        context.tooltips = &kept.ports;
        return context;
    }

    Client::Core::Expected<void, std::string> Hud()
    {
        GameHudContext context = Context();
        return HudWith(context);
    }

    // The context of the last frame drawn, for a port that asks where its piece lies while it is drawn.
    const GameHudContext* drawing = nullptr;

    // Hud() with the test's own `notices.show`.
    Client::Core::Expected<void, std::string> HudKeepingTheNoticesPort()
    {
        keepNoticesPort = true;
        return Hud();
    }

    [[nodiscard]] const Client::Hud::HeroNoticesView& Warnings() const
    {
        return shownNotices.at(Client::Hud::HeroNoticeLayer::Warnings);
    }

    // The HUD's frame with the bar's documents (DocumentBar), which draw it afresh, or with `ports` if there are some.
    Client::Core::Expected<void, std::string> HudWith(GameHudContext& context)
    {
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(context.world);
        documents->layers.clear();
        states.bar = ports != nullptr ? ports : documents->Ports();
        states.friendIcons = friendIcons;
        states.mapBanner = mapBanner;
        // The notices' views as their documents are handed them, each layer's last.
        if (!keepNoticesPort)
        {
            notices.show = [this](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
            { shownNotices.insert_or_assign(layer, view); };
        }
        states.heroNotices = &notices;
        // The bubbles' and the signs' views as their documents are handed them.
        context.world.States().chat.bubblePorts.show = [this](const Client::Chat::BubblesView& view)
        { shownBubbles = view; };
        shopSigns.show = [this](const Client::PersonalShop::ShopSignsView& view) { shownSigns = view; };
        states.shopSigns = &shopSigns;
        drawing = &context;
        Client::Hud::DrawTheSands(sprites, context, context.world.Crywolf().sandOverlay);
        return Client::Hud::DrawTheHud(context, states);
    }

    // The frame's quads in order: the batch's (QuadsOf) and, where each of the bar's layers was shown, the documents'
    // (their texts aside).
    std::vector<DrawnQuad> FrameQuads() const
    {
        std::vector<DrawnQuad> quads;
        auto layer = documents->layers.begin();
        const auto documentsUpTo = [&quads, &layer, this](std::size_t vertex)
        {
            for (; layer != documents->layers.end() && layer->batchVertices <= vertex; ++layer)
            {
                for (const Client::Tests::DocumentQuad& quad : layer->quads)
                {
                    if (quad.text.empty())
                        quads.push_back(DrawnByTheDocuments(quad));
                }
            }
        };
        for (const DrawnQuad& quad : QuadsOf(sprites))
        {
            documentsUpTo(quad.vertex);
            quads.push_back(quad);
        }
        documentsUpTo(sprites.Vertices().size());
        return quads;
    }

    // The frame's quads of `slots`, in order.
    std::vector<DrawnQuad> FrameQuadsOfSlots(std::initializer_list<std::uint16_t> slots) const
    {
        std::vector<DrawnQuad> quads;
        for (const DrawnQuad& quad : FrameQuads())
        {
            if (quad.slot && std::ranges::find(slots, *quad.slot) != slots.end())
                quads.push_back(quad);
        }
        return quads;
    }

    // The view ShowTheGameCursor shows the cursor's document.
    Client::Core::Expected<Client::Ui::CursorView, std::string> Cursor()
    {
        GameHudContext context = Context();
        Client::Ui::CursorView shown;
        const Client::Ui::CursorPorts cursorPorts{.show = [&shown](const Client::Ui::CursorView& view)
                                                  { shown = view; }};
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(context.world);
        states.cursor = &cursorPorts;
        const auto drawn = Client::Hud::ShowTheGameCursor(context, states);
        if (!drawn.HasValue())
            return Client::Core::Unexpected(drawn.Error());
        return shown;
    }

    Client::Kernel::ActorState& Hero()
    {
        return world.Hero();
    }

    // The quick slot's count: potions in row 0 of the inventory.
    void PutPotion(std::size_t cell, std::uint16_t type, std::uint8_t count)
    {
        ItemState& item = world.Inventory().cells[cell];
        item.id = type;
        item.durability = count;
        item.occupied = 1;
    }

    void TheLorenciaHero()
    {
        Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        own.level = 1;
        own.experience = 0;
        own.nextExperience = 100;
        own.life = 1421;
        own.maxLife = 31131;
        own.mana = 10613;
        own.maxMana = 10613;
        own.bp = 17749;
        own.maxBp = 17749;
        own.byte6a = 1;
        own.words6c[0] = 0x2c;
        own.equipment[8].id = 0x1a00;
        own.equipment[8].durability = 245;
        Client::Kernel::ActorState& hero = Hero();
        hero.cellX = 143;
        hero.cellY = 120;
        hero.skillIndex = 0;
        hero.pet.model = 0x1c12;
        PutPotion(0, 0x1c00, 255);
        PutPotion(1, 0x1c01, 255);
        PutPotion(2, 0x1c03, 143);
        PutPotion(8, 0x1c04, 255);
        PutPotion(9, 0x1c05, 255);
        PutPotion(10, 0x1c06, 250);
        mouse = {356, 193};
        sprites.Begin(Screen1024);
    }

    WorldState world;
    CrtRandom random{Seed};
    Client::Tests::WindowPanels windowPanels{world, random};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Tests::KeptViews kept;
    float worldClock = 0.0f;
    std::uint32_t tickCount = 0;
    Client::Ui::Point mouse{};
    std::optional<Client::Tests::DocumentBar> documents;
    const Client::Hud::BarPorts* ports = nullptr;
    const Client::Hud::FriendIconsPorts* friendIcons = nullptr;
    const Client::Hud::MapBannerPorts* mapBanner = nullptr;
    Client::Items::UiItemResources* uiItems = nullptr;
    bool leftDown = false;
    bool controlDown = false;
    const Client::Kernel::GameProjection* projection = nullptr;
    Client::Tables::GameData data;

    // What the siege's documents are shown (events Task 14): the HUD draws none of those pieces.
    struct ShownToTheSiege
    {
        bool clock = false;
        bool skill = false;
        std::int32_t weapon = 0;
        bool gate = false;
        Client::CastleSiege::SwitchHoldersView holders{};
    };
    ShownToTheSiege siegeShown;
    Client::CastleSiege::SiegePorts siegePorts;

    // The port that keeps them, and `then` for each show, as the game's documents take them.
    void KeepTheSiegeViews(std::function<void(Client::CastleSiege::SiegeLayer)> then = {})
    {
        siegePorts.show = [this, then = std::move(then)](Client::CastleSiege::SiegeLayer layer,
                                                         const Client::CastleSiege::SiegeViews& views)
        {
            if (views.clock != nullptr)
                siegeShown.clock = views.clock->shown;
            if (views.skill != nullptr)
                siegeShown.skill = views.skill->shown;
            if (views.weapon != nullptr)
                siegeShown.weapon = views.weapon->mode;
            if (views.gate != nullptr)
                siegeShown.gate = views.gate->shown;
            if (views.holders != nullptr)
                siegeShown.holders = *views.holders;
            if (then)
                then(layer);
            return true;
        };
        world.States().castleSiege.siegePorts = &siegePorts;
    }
};

TEST_F(GameHudTest, TheLorenciaFrameDrawsTheQuadsOfTheTrace)
{
    TheLorenciaHero();
    // The helper (0x5ab26c) opens the own record once more for its durability.
    const CrtRandom expected = Advanced(random, HudBaseDraws + OwnRecordCloseRandoms + SkillIconDraws);

    const auto drawn = Hud();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const auto cursor = Cursor();
    ASSERT_TRUE(cursor.HasValue()) << cursor.Error();

    const std::vector<DrawnQuad> quads = FrameQuads();
    const std::vector<TraceQuad>& trace = LorenciaFrameQuads();
    // The trace's first four are the helper's gauge, which its document draws: the view says where and how full.
    constexpr std::size_t GaugeQuads = 4;
    // The last two are the cursor, shown twice, which its document draws too: the view says where.
    constexpr std::size_t CursorQuads = 2;
    ASSERT_EQ(quads.size() + GaugeQuads + CursorQuads, trace.size());
    EXPECT_EQ(cursor.Value().kind, Client::Ui::CursorKind::Normal);
    EXPECT_FLOAT_EQ(cursor.Value().left * 1.6f, trace.back().first[0]);
    EXPECT_FLOAT_EQ(768.0f - (cursor.Value().top * 1.6f), trace.back().first[1]);
    for (std::size_t i = 0; i < quads.size(); ++i)
        ExpectTheTraceQuad(quads[i], trace[i + GaugeQuads]);
    EXPECT_EQ(Warnings().helper.gaugeLeft, 575.0f);
    EXPECT_EQ(Warnings().helper.gaugeTop, 16.0f);
    EXPECT_EQ(Warnings().helper.fill, 48);
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(world.OwnRecordDepth(), 0);
    EXPECT_EQ(world.SkillDepths()[0x2c], 0);
    // Life below 20 %: the sound 0x22 of 0x5a97c3.
    EXPECT_EQ(sound, Client::Audio::SoundId{0x22});
    // The only text is the helper's name, which ends at x = 575 + 50.
    EXPECT_TRUE(text.texts.empty());
    const auto record = Client::Tables::ItemRecordAt(
        data.items->table, static_cast<std::size_t>(Client::Tables::FirstCodeOf(Client::Tables::ItemGroup::Helpers)));
    ASSERT_TRUE(record.has_value());
    ASSERT_TRUE(Warnings().helper.shown);
    EXPECT_EQ(Warnings().helper.text, Client::Items::ItemRecordName(*record));
    EXPECT_EQ(Warnings().helper.end, 575 + 50);
    EXPECT_EQ(Warnings().helper.top, 4);
    EXPECT_FALSE(Warnings().durability.shown && !Warnings().durability.rows.empty());
}

TEST_F(GameHudTest, TheBaseStateSpendsTheRandomsOfItsAccessesAndLeavesTheTextColors)
{
    const CrtRandom expected = Advanced(random, HudBaseDraws);

    const auto drawn = Hud();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(world.OwnRecordDepth(), 0);
    EXPECT_EQ(Hero().cellXAccesses, 0);
    EXPECT_EQ(Hero().cellYAccesses, 0);
    EXPECT_TRUE(text.texts.empty());
    EXPECT_FALSE(sound.has_value());
    // The bottom bar leaves white on black (0x5a92a6) and turns off the durability warning.
    const Client::Kernel::HudState& hud = world.Hud();
    EXPECT_EQ(hud.textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(hud.textColors.background, PackedColor{0xff000000u});
    EXPECT_EQ(hud.durabilityWarning, 0);
}

// 0x5a9881 and 0x5a9934: the orbs' helps ask the bar's documents. With the mana's zone under the mouse, over the
// life orb's rectangle, the mana's help is shown and the life's is not.
TEST_F(GameHudTest, TheBarsHelpsAskItsZones)
{
    mouse = {120, 456};
    std::optional<Client::Hud::BarView> shown;
    const Client::Hud::BarPorts moved{.inZone = [](std::string_view zone, int /*index*/) { return zone == "mana"; },
                                      .show =
                                          [&shown](Client::Hud::BarLayer layer, const Client::Hud::BarView& view)
                                      {
                                          if (layer == Client::Hud::BarLayer::Barra)
                                              shown = view;
                                      }};
    ports = &moved;

    ASSERT_TRUE(Hud().HasValue());

    ASSERT_TRUE(shown.has_value());
    EXPECT_TRUE(shown->mana.help.shown);
    EXPECT_FALSE(shown->life.help.shown);
}

// 0x5a9796..0x5a97b8: the 26 (0x4d3510) and the 27 (0x4d3820) write the life and mana the orbs read: with 25 of 100
// the life orb lacks 0.75 (v = 36 / 64) and with 50 of 100 the mana orb lacks 0.5 (v = 24 / 64).
TEST_F(GameHudTest, TheLifeAndTheManaPacketsMoveTheOrbs)
{
    const auto orbV = [&](std::uint16_t slot)
    {
        const std::vector<DrawnQuad> quads = FrameQuads();
        const auto orb = std::ranges::find(quads, std::optional<std::uint16_t>{slot}, &DrawnQuad::slot);
        return orb == quads.end() ? -1.0f : orb->first.v;
    };
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_EQ(orbV(0xea), 0.0f);
    EXPECT_EQ(orbV(0xeb), 0.0f);

    namespace Inventory = Client::Protocol::Items;
    ASSERT_TRUE(Client::Items::In::ApplyLifeRefill(Inventory::LifeRefill{.place = Inventory::CurrentPlace, .life = 25},
                                                   world, random)
                    .HasValue());
    ASSERT_TRUE(Client::Items::In::ApplyManaRefill(
                    Inventory::ManaRefill{.place = Inventory::CurrentPlace, .mana = 50, .bp = 0}, world, random)
                    .HasValue());
    sprites.Begin(Screen640);
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_EQ(orbV(0xea), 0.5625f);
    EXPECT_EQ(orbV(0xeb), 0.375f);
}

// 0x5a7539..0x5a7604: in Tarkan, the two additive sands with (0.3, 0.3, 0.25), first the slow one and then the fast
// one, with the clock's u: ((int) T % 100000) · speed.
TEST_F(GameHudTest, TarkanSlidesItsTwoSandsWithTheClock)
{
    world.CurrentMap() = Client::Maps::MapId{8};
    worldClock = 123456.75f;
    ASSERT_TRUE(Hud().HasValue());

    const std::vector<DrawnQuad> quads = QuadsOf(sprites);
    ASSERT_GE(quads.size(), 2u);
    EXPECT_EQ(quads[0].slot, 0x5c2);
    EXPECT_EQ(quads[1].slot, 0x5c3);
    for (std::size_t i = 0; i < 2; ++i)
    {
        EXPECT_EQ(quads[i].blend, BlendMode::Additive);
        EXPECT_EQ(quads[i].color, (Color{0.3f, 0.3f, 0.25f, 1.0f}));
    }
    EXPECT_EQ(quads[0].first.u, static_cast<float>(23456.0 * static_cast<double>(0.0002f)));
    EXPECT_EQ(quads[1].first.u, static_cast<float>(23456.0 * static_cast<double>(0.001f)));
}

// 0x5a760e: in Crywolf, the smoke of 0x435930 only once: the fast one with normal blending and (0.4, 0.4, 0.45), the
// slow one additive, and 0x576353c at 0.
TEST_F(GameHudTest, CrywolfDrawsItsSmokeOnce)
{
    world.CurrentMap() = Client::Maps::MapId{34};
    world.Crywolf().sandOverlay = 1;
    ASSERT_TRUE(Hud().HasValue());

    std::vector<DrawnQuad> quads = QuadsOf(sprites);
    ASSERT_GE(quads.size(), 2u);
    EXPECT_EQ(quads[0].slot, 0x5c3);
    EXPECT_EQ(quads[0].blend, BlendMode::Alpha);
    EXPECT_EQ(quads[0].color, (Color{0.4f, 0.4f, 0.45f, 1.0f}));
    EXPECT_EQ(quads[1].slot, 0x5c2);
    EXPECT_EQ(quads[1].blend, BlendMode::Additive);
    EXPECT_EQ(world.Crywolf().sandOverlay, 0);

    sprites.Begin(Screen640);
    ASSERT_TRUE(Hud().HasValue());
    quads = FrameQuads();
    ASSERT_FALSE(quads.empty());
    EXPECT_NE(quads[0].slot, 0x5c3);
}

// The sands and the smoke (0x42b100 in the siege) set each quad's blend and color, whatever the world left in the
// batch.
TEST_F(GameHudTest, TheSandsAndTheSmokeAreTheSameWhateverTheBatchHolds)
{
    struct Sands
    {
        Client::Maps::MapId map;
        BlendMode first;
        Color color;
    };
    const std::array<Sands, 3> maps{{{Client::Maps::TarkanMap, BlendMode::Additive, {0.3f, 0.3f, 0.25f, 1.0f}},
                                     {Client::Maps::CrywolfMap, BlendMode::Alpha, {0.4f, 0.4f, 0.45f, 1.0f}},
                                     {Client::Maps::CastleSiegeMap, BlendMode::Alpha, {0.3f, 0.3f, 0.25f, 1.0f}}}};
    world.CastleFlags().siegeActive = true;
    for (const Sands& expected : maps)
    {
        for (const BlendMode left : Client::Tests::OddBlends)
        {
            SCOPED_TRACE(std::to_string(static_cast<int>(expected.map)) + " after " +
                         std::to_string(static_cast<int>(left)));
            world.CurrentMap() = expected.map;
            world.Crywolf().sandOverlay = 1;
            sprites.Begin(Screen640);
            Client::Tests::LeaveTheBatchOdd(sprites, left);

            ASSERT_TRUE(Hud().HasValue());

            const std::vector<DrawnQuad> quads = QuadsOf(sprites);
            ASSERT_GE(quads.size(), 2u);
            EXPECT_EQ(quads[0].blend, expected.first);
            EXPECT_EQ(quads[1].blend, BlendMode::Additive);
            EXPECT_EQ(quads[0].color, expected.color);
            EXPECT_EQ(quads[1].color, expected.color);
        }
    }
}

// 0x5aac20: an equipped item with low durability shows its warning with the Item.bmd name and the count, in color, and
// leaves its number at D+0x44.
TEST_F(GameHudTest, AWornItemShowsItsWarningAndMarksIt)
{
    ItemState& sword = world.OwnCharacter().equipment[0];
    sword.id = 0;
    sword.durability = 1;
    const auto record = Client::Tables::ItemRecordAt(data.items->table, 0);
    ASSERT_TRUE(record.has_value());
    const std::uint16_t maximum = Client::Items::MaxDurability(sword, *record, 0);
    ASSERT_GT(maximum, 5);

    ASSERT_TRUE(Hud().HasValue());
    ASSERT_EQ(Warnings().durability.rows.size(), 1u);
    EXPECT_EQ(Warnings().durability.rows[0].text,
              Client::Items::ItemRecordName(*record) + " (1/" + std::to_string(maximum) + ")");
    EXPECT_EQ(Warnings().durability.rows[0].kind, Client::Hud::NearlyBrokenWarning);
    EXPECT_EQ(Warnings().durability.rows[0].top, 15);
    // Mode 4: it ends at the world's width.
    EXPECT_EQ(Warnings().durability.left, 640);

    ASSERT_TRUE(Hud().HasValue());
    EXPECT_EQ(sword.warning, 7);

    // Broken: the 8, white on red.
    sword.durability = 0;
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_EQ(sword.warning, 8);
    ASSERT_EQ(Warnings().durability.rows.size(), 1u);
    EXPECT_EQ(Warnings().durability.rows[0].kind, Client::Hud::BrokenWarning);

    // Without the strength it asks for (D+0x1e against +0x2a + the strength), the 3, even if the durability is enough.
    sword.durability = static_cast<std::uint8_t>(maximum);
    sword.requiredStrength = 10;
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_EQ(sword.warning, 3);
}

// 0x5ab810: the arrows in the right hand show Text 351 with theirs and the inventory's, at x = width − 0x5a with a
// width of 640, and the helper goes down to y = 24.
TEST_F(GameHudTest, TheArrowsShowTheirCountAndPushTheHelperDown)
{
    ItemState& arrows = world.OwnCharacter().equipment[0];
    arrows.id = 0x80f;
    arrows.durability = 100;
    world.OwnCharacter().equipment[8].id = 0x1a00;
    world.OwnCharacter().equipment[8].durability = 255;
    Hero().pet.model = 0x1c12;

    ASSERT_TRUE(Hud().HasValue());

    ASSERT_EQ(Warnings().ammo.size(), 1u);
    const auto format = Client::Ui::TextAt(&*data.text, 351);
    ASSERT_TRUE(format.has_value());
    const std::array<std::string_view, 2> arguments{"100", "0"};
    const std::string composed = Client::Ui::PlaceArguments(*format, arguments);
    EXPECT_EQ(Warnings().ammo[0].text, composed);
    EXPECT_EQ(Warnings().ammo[0].left, 640 - 0x5a);
    EXPECT_EQ(Warnings().ammo[0].top, 4);
    EXPECT_EQ(world.Hud().arrowsTextWidth,
              static_cast<std::int32_t>(composed.size()) * Client::Tests::RecordingTextDrawer::LetterWidth);
    ASSERT_TRUE(Warnings().helper.shown);
    EXPECT_EQ(Warnings().helper.top, 24);
}

// 0x5ab810's offsets by the registry's resolution (0x5a, 0x4b, 0x41, 0x3a and 10): the count switches on the canvas
// with its width capped at 1,024 (ADR 0031, ADR 0032), so from 1,024 up it keeps 1,024's 0x41, at 1,280 × 1,024 and
// 1,600 × 1,200 too (they were 1280's 0x3a and its 46 at 1600 while those sizes stretched).
TEST_F(GameHudTest, FromTheThirdWidthOnTheArrowsKeepTheOffsetOf1024)
{
    ItemState& arrows = world.OwnCharacter().equipment[0];
    arrows.id = 0x80f;
    arrows.durability = 100;
    constexpr std::array<std::pair<Client::Core::PixelSize, int>, 3> Offsets{
        {{{1024, 768}, 0x41}, {{1280, 1024}, 0x41}, {{1600, 1200}, 0x41}}};
    for (const auto& [screen, offset] : Offsets)
    {
        SCOPED_TRACE(screen.width);
        sprites.Begin(screen);

        ASSERT_TRUE(Hud().HasValue());

        ASSERT_FALSE(Warnings().ammo.empty());
        EXPECT_EQ(Warnings().ammo[0].left, 640 - offset);
    }
}

// ADR 0031: on an anchored screen the arrows count switches on its canvas as at 1024, the widest it takes.
TEST_F(GameHudTest, OnAWideScreenTheArrowsCountIsPlacedAsAt1024)
{
    ItemState& arrows = world.OwnCharacter().equipment[0];
    arrows.id = 0x80f;
    arrows.durability = 100;
    sprites.Begin(Client::Core::PixelSize{1920, 1080});

    ASSERT_TRUE(Hud().HasValue());

    ASSERT_FALSE(Warnings().ammo.empty());
    EXPECT_EQ(Warnings().ammo[0].left, 640 - 0x41);
}

// The warnings' shared edge is known also with the trade open, which has no durability rows: the windows and the party
// take off it what they take off the arrows' count.
TEST_F(GameHudTest, TheWarningsEdgeIsKnownWithTheTradeOpen)
{
    struct Case
    {
        std::uint8_t inventory = 0;
        std::uint8_t trade = 0;
        std::uint8_t partyWindow = 0;
        std::int32_t partyCount = 0;
        int edge = 0;
    };
    constexpr std::array<Case, 5> Cases{{
        {0, 0, 0, 0, 640},
        {1, 0, 0, 0, 450},
        {1, 1, 0, 0, 260},
        {1, 1, 0, 2, 200},
        {0, 0, 1, 2, 440},
    }};
    for (const Case& one : Cases)
    {
        SCOPED_TRACE(one.edge);
        world.Panels().inventory = one.inventory;
        world.Panels().trade = one.trade;
        world.Panels().party = one.partyWindow;
        world.Hud().partyCount = one.partyCount;
        for (auto& slot : world.Party().slots)
            slot.actorIndex = Client::Kernel::PartyMemberNotInView;

        const auto drawn = Hud();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(Warnings().durability.shown, one.trade == 0);
        EXPECT_EQ(Warnings().durability.left, one.edge);
    }
}

constexpr std::uint16_t DragonSlot = 0xe9;

// ADR 0031 (the bar whole and centered, his choice of 2026-12-04): on a wide screen the bottom bar is drawn on the
// Hud canvas, with the world at its sides. Its three pieces and the two orbs sit where 640 × 480 puts them, grown by
// 2 (the Hud's ceiling at 1080p, decision 10) and 320 pixels to the right, on the screen's bottom (GL's y). The
// dragons, which frame a bar as wide as the screen, are not drawn.
TEST_F(GameHudTest, OnAWideScreenTheBarIsWholeAndCentered)
{
    const std::initializer_list<std::uint16_t> barSlots{0xe6, 0xe7, 0xe8, 0xea, 0xeb};
    ASSERT_TRUE(Hud().HasValue());
    const std::vector<DrawnQuad> at640 = FrameQuadsOfSlots(barSlots);
    ASSERT_EQ(FrameQuadsOfSlots({DragonSlot}).size(), 2U);

    sprites.Begin(Client::Core::PixelSize{1920, 1080});
    {
        const Client::Render::CanvasScope hud(sprites, Client::Render::Canvas::Hud);
        ASSERT_TRUE(Hud().HasValue());
    }

    const std::vector<DrawnQuad> at1920 = FrameQuadsOfSlots(barSlots);
    EXPECT_TRUE(FrameQuadsOfSlots({DragonSlot}).empty());
    ASSERT_EQ(at1920.size(), at640.size());
    ASSERT_GE(at1920.size(), 5U);
    for (std::size_t quad = 0; quad < at1920.size(); ++quad)
    {
        SCOPED_TRACE(quad);
        EXPECT_EQ(at1920[quad].slot, at640[quad].slot);
        EXPECT_NEAR(at1920[quad].first.x, 320.0f + 2.0f * at640[quad].first.x, 1e-3f);
        EXPECT_NEAR(at1920[quad].third.x, 320.0f + 2.0f * at640[quad].third.x, 1e-3f);
        EXPECT_NEAR(at1920[quad].first.y, 2.0f * at640[quad].first.y, 1e-3f);
        EXPECT_NEAR(at1920[quad].third.y, 2.0f * at640[quad].third.y, 1e-3f);
    }
    EXPECT_EQ(at1920[0].slot, 0xe6);
    EXPECT_FLOAT_EQ(at1920[0].first.x, 320.0f);
    EXPECT_EQ(at1920[2].slot, 0xe8);
    EXPECT_FLOAT_EQ(at1920[2].third.x, 1600.0f);
}

// At 4:3 anchored (1152 × 864) the bar fills the width, so the dragons stand on its ends.
TEST_F(GameHudTest, AtFourByThreeTheDragonsStandOnTheBar)
{
    sprites.Begin(Client::Core::PixelSize{1152, 864});
    {
        const Client::Render::CanvasScope hud(sprites, Client::Render::Canvas::Hud);
        ASSERT_TRUE(Hud().HasValue());
    }

    const std::vector<DrawnQuad> dragons = FrameQuadsOfSlots({DragonSlot});
    ASSERT_EQ(dragons.size(), 2U);
    EXPECT_FLOAT_EQ(dragons[0].first.x, 0.0f);
    EXPECT_FLOAT_EQ(dragons[1].third.x, 1152.0f);
}

// [Video] BarDragons forces them: hidden takes them away at 1024 × 768, and shown puts them on a wide screen, at the
// bar's ends.
TEST_F(GameHudTest, TheConfigForcesTheDragons)
{
    world.GameUi().barDragons = Client::Ui::BarDragons::Hidden;
    sprites.Begin(Screen1024);
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_TRUE(FrameQuadsOfSlots({DragonSlot}).empty());

    world.GameUi().barDragons = Client::Ui::BarDragons::Shown;
    sprites.Begin(Client::Core::PixelSize{1920, 1080});
    {
        const Client::Render::CanvasScope hud(sprites, Client::Render::Canvas::Hud);
        ASSERT_TRUE(Hud().HasValue());
    }
    const std::vector<DrawnQuad> dragons = FrameQuadsOfSlots({DragonSlot});
    ASSERT_EQ(dragons.size(), 2U);
    EXPECT_FLOAT_EQ(dragons[0].first.x, 320.0f);
    EXPECT_FLOAT_EQ(dragons[1].third.x, 1600.0f);
}

TEST(BarDragonsTest, AutoDrawsThemWhileTheBarFillsTheWidth)
{
    using Client::Hud::BarDragonsShown;
    using Client::Render::ScreenLayout;
    using Client::Ui::BarDragons;
    EXPECT_TRUE(BarDragonsShown(ScreenLayout::For(Screen640), BarDragons::Auto));
    EXPECT_TRUE(BarDragonsShown(ScreenLayout::For({1280, 1024}), BarDragons::Auto));
    EXPECT_TRUE(BarDragonsShown(ScreenLayout::For({1152, 864}), BarDragons::Auto));
    EXPECT_FALSE(BarDragonsShown(ScreenLayout::For({1680, 1050}), BarDragons::Auto));
    EXPECT_FALSE(BarDragonsShown(ScreenLayout::For({1920, 1080}), BarDragons::Auto));
    EXPECT_FALSE(BarDragonsShown(ScreenLayout::For({2560, 1080}), BarDragons::Auto));
    EXPECT_TRUE(BarDragonsShown(ScreenLayout::For({1920, 1080}), BarDragons::Shown));
    EXPECT_FALSE(BarDragonsShown(ScreenLayout::For(Screen640), BarDragons::Hidden));
}

// 1,600 × 1,280 fits 2.5×: at 100 % the Hud stops at 2× (ADR 0031 decision 10), 1,280 of its 1,600 pixels, and from
// 125 % the bar fills the width again.
TEST(BarDragonsTest, PastTheHudCeilingTheBarNoLongerFillsTheWidth)
{
    using Client::Hud::BarDragonsShown;
    using Client::Render::ScreenLayout;
    using Client::Ui::BarDragons;
    EXPECT_FALSE(BarDragonsShown(ScreenLayout::For({1600, 1280}), BarDragons::Auto));
    const Client::Tests::ScopedInterfaceScale larger(125);
    EXPECT_TRUE(BarDragonsShown(ScreenLayout::For({1600, 1280}), BarDragons::Auto));
}

// 10 and 22 (CL8 milestone 3): the macro brake draws "Macro Time" centered in the world, at y = 0x188; with the chat
// field open, the chat input's view shows the box and, with the F3 mode, its indicator (chat-entrada.rml draws them).
TEST_F(GameHudTest, TheMacroTimeAndTheChatBoxAreShown)
{
    std::optional<Client::Chat::ChatInputView> chatInput;
    world.States().chat.ports.show = [&chatInput](Client::Chat::ChatLayer layer, const Client::Chat::ChatViews& views)
    {
        if (layer == Client::Chat::ChatLayer::Input)
            chatInput = views.input;
    };
    world.Hud().macroTime = Client::Ui::MacroLockSteps;
    world.GameUi().chatOpen = true;

    ASSERT_TRUE(Hud().HasValue());

    const Client::Hud::MacroView& macro = shownNotices.at(Client::Hud::HeroNoticeLayer::Macro).macro;
    ASSERT_TRUE(macro.shown);
    EXPECT_FLOAT_EQ(macro.left, (640 - 50) / 2);
    EXPECT_EQ(macro.fill, 50);
    ASSERT_TRUE(chatInput.has_value());
    EXPECT_TRUE(chatInput->boxShown);
    EXPECT_TRUE(chatInput->whisperMode);
}

// 0x5aaa77: with the whisper field chosen, the other places' names, which are the server's bytes.
TEST_F(GameHudTest, TheWhisperNamesAreReadInTheServersEncoding)
{
    std::optional<Client::Chat::ChatInputView> chatInput;
    world.States().chat.ports.show = [&chatInput](Client::Chat::ChatLayer layer, const Client::Chat::ChatViews& views)
    {
        if (layer == Client::Chat::ChatLayer::Input)
            chatInput = views.input;
    };
    world.GameUi().chatOpen = true;
    world.Encodings().server = Client::Core::TextEncoding::Windows1251;
    Client::Ui::ChatInputState& input = world.ChatInput();
    input.field = Client::Ui::WhisperField;
    input.whisperNameAt = 0;
    Client::Ui::CopyIntoTheBuffer(input.whisperNames[1], "\xc8\xe2\xe0\xed");

    ASSERT_TRUE(Hud().HasValue());

    ASSERT_TRUE(chatInput.has_value());
    ASSERT_FALSE(chatInput->whisperNames.empty());
    EXPECT_EQ(chatInput->whisperNames[0].second, "Иван");
}

// 0x5a5860 with a command skill (0x78 to 0x7c): the command atlas (300) and its number from 1, without the wait.
TEST_F(GameHudTest, ACommandSkillDrawsItsIconAndItsNumber)
{
    world.OwnCharacter().byte6a = 1;
    Hero().skillIndex = 0x79;
    const CrtRandom expected = Advanced(random, HudBaseDraws + SkillIconDraws);

    ASSERT_TRUE(Hud().HasValue());

    EXPECT_EQ(random.State(), expected.State());
    const std::vector<DrawnQuad> quads = FrameQuads();
    const auto icon = std::ranges::find_if(quads, [](const DrawnQuad& quad) { return quad.slot == 300; });
    ASSERT_NE(icon, quads.end());
    // The atlas's second one: u from 32/256 to 64/256.
    EXPECT_FLOAT_EQ(icon->first.u, 0.125f);
    EXPECT_FLOAT_EQ(icon->third.u, 0.25f);
    const auto number = std::next(icon);
    ASSERT_NE(number, quads.end());
    EXPECT_EQ(number->slot, DigitSlot);
    EXPECT_EQ(ColorBytes(number->color), ColorBytes(Color{1.0f, 0.9f, 0.8f, 1.0f}));
    // The 2, at (308 − 4.5, 470).
    EXPECT_FLOAT_EQ(number->first.u, 0.125f);
    EXPECT_FLOAT_EQ(number->first.x, 303.5f);
}

// 0x5aa29d filters hidden==1 and 43..48; 0x5aa2b0 subtracts 46 only once, without paging again to the shown 41.
TEST_F(GameHudTest, TheOpenSkillListDrawsTheNativeRowsColorsAndAccesses)
{
    const auto skills = SkillsForTheList();
    auto& own = world.OwnCharacter();
    for (std::size_t slot = 0; slot < 41; ++slot)
        own.SetSkillAt(slot, 1);
    own.SetSkillAt(41, 2); // hidden==2 is drawn too, though the rules tint it for lacking 0x200.
    own.SetSkillAt(42, 9);
    own.SetSkillAt(43, 0x43);
    own.SetSkillAt(63, 0x11);
    own.byte6a = 45;
    own.byte6b = 1;
    own.energy = 100;
    Hero().skillIndex = 63;
    Hero().flags78 = 0x200;
    world.GameUi().skillListOpen = 1;
    auto context = Context();
    context.skills = &skills;

    const auto drawn = HudWith(context);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    std::vector<DrawnQuad> icons;
    for (const auto& quad : FrameQuads())
        if (quad.slot == 0x12a && quad.first.y > 36.0f)
            icons.push_back(quad);
    ASSERT_EQ(icons.size(), 43u);
    EXPECT_FLOAT_EQ(icons[0].first.x, 0.0f);
    EXPECT_FLOAT_EQ(icons[0].first.y, 110.0f); // GL flips Y: 480 − 370.
    EXPECT_FLOAT_EQ(icons[19].first.x, 608.0f);
    EXPECT_FLOAT_EQ(icons[20].first.x, 0.0f);
    EXPECT_FLOAT_EQ(icons[20].first.y, 156.0f);
    EXPECT_FLOAT_EQ(icons[40].first.x, 640.0f);
    EXPECT_FLOAT_EQ(icons[40].first.y, 156.0f);
    EXPECT_FLOAT_EQ(icons.back().first.x, 704.0f);
    EXPECT_EQ(ColorBytes(icons.front().color), ColorBytes(Color{0.6f, 0.7f, 0.8f, 1.0f}));
    EXPECT_EQ(ColorBytes(icons.back().color), ColorBytes(Color{1.0f, 0.9f, 0.8f, 1.0f}));
    const int listDraws = 44 * 60 + 43 * SkillIconDraws;
    EXPECT_EQ(random.State(), Advanced(CrtRandom(Seed), HudBaseDraws + SkillIconDraws + listDraws).State());
    EXPECT_EQ(world.OwnRecordDepth(), 0);
}

TEST_F(GameHudTest, TheOpenListAddsRavenCommandsOnlyWhenTheRavenExists)
{
    const auto skills = SkillsForTheList();
    world.OwnCharacter().byte6a = 1;
    Hero().skillIndex = 0x79;
    Hero().darkSpirit.emplace();
    world.GameUi().skillListOpen = 1;
    auto context = Context();
    context.skills = &skills;
    const auto drawn = HudWith(context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    std::vector<DrawnQuad> commands;
    for (const auto& quad : FrameQuads())
        if (quad.slot == 300 && std::abs(quad.first.y - 150.0f) < 0.001f)
            commands.push_back(quad);
    ASSERT_EQ(commands.size(), 4u);
    for (std::size_t i = 0; i < commands.size(); ++i)
    {
        EXPECT_FLOAT_EQ(commands[i].first.x, 256.0f + 32.0f * static_cast<float>(i));
        EXPECT_FLOAT_EQ(commands[i].third.y, 114.0f);
        EXPECT_EQ(ColorBytes(commands[i].color),
                  ColorBytes(i == 1 ? Color{1.0f, 0.9f, 0.8f, 1.0f} : Color{0.6f, 0.7f, 0.8f, 1.0f}));
    }
    // The raven also turns on its HUD of 0x418460, which queries the equipment with its own close.
    EXPECT_EQ(random.State(),
              Advanced(CrtRandom(Seed), HudBaseDraws + OwnRecordCloseRandoms + 5 * SkillIconDraws).State());
    Hero().darkSpirit.reset();
    sprites.Begin(Screen640);
    ASSERT_TRUE(HudWith(context).HasValue());
    for (const auto& quad : FrameQuads())
        EXPECT_FALSE(quad.slot == 300 && std::abs(quad.first.y - 150.0f) < 0.001f);
}

TEST_F(GameHudTest, TheOrdinarySkillDrawsTheHotkeyOfTheChosenCharacter)
{
    const auto skills = SkillsForTheList();
    auto& own = world.OwnCharacter();
    own.byte6a = 1;
    own.SetSkillAt(0, 0x11);
    own.skillKeys[0][0] = 3;
    own.skillKeys[3][0] = 7;
    auto context = Context();
    context.skills = &skills;
    context.chosenSlot = std::uint8_t{3};
    ASSERT_TRUE(HudWith(context).HasValue());
    const auto quads = FrameQuads();
    const auto key = std::ranges::find_if(quads,
                                          [](const DrawnQuad& quad)
                                          {
                                              return quad.slot == DigitSlot &&
                                                     std::abs(quad.first.x - 303.5f) < 0.001f &&
                                                     std::abs(quad.first.y - 10.0f) < 0.001f;
                                          });
    ASSERT_NE(key, quads.end());
    EXPECT_FLOAT_EQ(key->first.u, 7.0f / 16.0f);
    EXPECT_EQ(ColorBytes(key->color), ColorBytes(Color{1.0f, 0.9f, 0.8f, 1.0f}));
    EXPECT_EQ(random.State(), Advanced(CrtRandom(Seed), HudBaseDraws + SkillIconDraws).State());
}

// 18. 0x5f7440: the party (0x5f0be0, the first thing) and the commands (0x40a650, almost at the end) at (0x1c2, 0):
// each fills its view, leaves the corner and hands the view to its document, so with no ports (this harness) they draw
// no quad of their own (social Task 3; the documents' drawing is in test_season1_party). In Lorencia and in Devias.
TEST_F(GameHudTest, TheEighteenthChildDrawsThePartyAndTheCommands)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Panels().party = 1;
        sprites.Begin(Screen640);
        const auto party = Hud();
        ASSERT_TRUE(party.HasValue()) << party.Error();
        EXPECT_TRUE(QuadsOf(sprites).empty());
        EXPECT_EQ(world.Hud().partyX, 0x1c2);

        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Panels().delegated.commands = 1;
        sprites.Begin(Screen640);
        const auto commands = Hud();
        ASSERT_TRUE(commands.HasValue()) << commands.Error();
        EXPECT_TRUE(QuadsOf(sprites).empty());
        EXPECT_EQ(world.Hud().commandsX, 0x1c2);
    }
}

// 18. and 30. (CL9 milestone 6, phase 3): the shop (0x5f4720), the warehouse (0x5f4e30) and the password box
// (0x5e9b10) through their ports, the shop at (0x104, 0). In Lorencia, Devias and Noria.
TEST_F(GameHudTest, TheNpcWindowsAndTheKeypadAreDrawn)
{
    for (const std::int32_t map : {0, 2, 3})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Panels().npcShop = 1;
        // The shop draws through its document's port.
        int shops = 0;
        world.States().npcWindows.ports.showShop = [&shops](const Client::Npc::ShopView&)
        {
            ++shops;
            return std::optional<Client::Kernel::ShopLayout>{};
        };
        sprites.Begin(Screen640);
        const auto shop = Hud();
        ASSERT_TRUE(shop.HasValue()) << shop.Error();
        EXPECT_EQ(shops, 1);
        EXPECT_EQ(world.GameUi().npcWindowX, 0x104);

        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Panels().warehouse = 1;
        world.GameUi().field78abb20 = 1;
        // The keypad draws through its document's port.
        int keypads = 0;
        world.States().keypadPorts.show = [&keypads](const Client::Warehouse::KeypadView&)
        {
            ++keypads;
            return std::optional<Client::Kernel::KeypadLayout>{};
        };
        int vaults = 0;
        world.States().npcWindows.ports.showVault = [&vaults](const Client::Npc::VaultView&)
        {
            ++vaults;
            return std::optional<Client::Kernel::VaultLayout>{};
        };
        sprites.Begin(Screen640);
        const auto warehouse = Hud();
        ASSERT_TRUE(warehouse.HasValue()) << warehouse.Error();
        EXPECT_EQ(vaults, 1);
        EXPECT_EQ(keypads, 1);
    }
}

// 0x5f75ef→0x5f7180: the HUD writes the corner 450 and shows the acceptance of panel 2000 through its port.
TEST_F(GameHudTest, TheHudDrawsThePanel2000ThroughItsWindowPass)
{
    for (const std::int32_t map : {0, 2, 3})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Panels().panel2000 = 1;
        int agreements = 0;
        world.States().npcWindows.ports.showAgreement = [&agreements](const Client::Npc::AgreementView&)
        {
            ++agreements;
            return std::optional<Client::Kernel::AgreementLayout>{};
        };
        sprites.Begin(Screen640);
        const auto drawn = Hud();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(world.Hud().inventoryX, 450);
        EXPECT_EQ(agreements, 1);
    }
}

// 19. 0x65dd70: the fade runs on every drawing (0x65dcd0) and the banner is shown until it turns off, at ((world width
// · rx − 166) · 0.5, ry · 220) of the screen, without scaling. In 1024 × 768, with the 640 world: x = 429 and y =
// 352.00003 (ry = 768 · 0x3b088889 is 1.6000001 in float). Its document is shown the view of every frame, off too.
TEST_F(GameHudTest, TheNineteenthChildShowsTheMapBannerWhileItFades)
{
    Client::Hud::MapBanner& banner = world.Hud().mapBanner;
    Client::Hud::ResetTheMapBanner(banner, 0);
    banner.image = "Interface\\lorencia.tga";
    std::vector<Client::Hud::MapBannerView> views;
    const Client::Hud::MapBannerPorts banners{.show = [&views](const Client::Hud::MapBannerView& view)
                                              { views.push_back(view); }};
    mapBanner = &banners;

    sprites.Begin(Screen1024);
    tickCount = 10;
    const auto off = Hud();
    ASSERT_TRUE(off.HasValue()) << off.Error();
    ASSERT_EQ(views.size(), 1u);
    EXPECT_EQ(views[0], Client::Hud::MapBannerView{});
    EXPECT_EQ(banner.last, 10u);

    Client::Hud::ShowTheMapBanner(banner, Client::Maps::MapId{0});
    sprites.Begin(Screen1024);
    tickCount = 30;
    const auto on = Hud();
    ASSERT_TRUE(on.HasValue()) << on.Error();
    const float alpha = std::bit_cast<float>(0x3e4ccccdu) + std::bit_cast<float>(0x3c75c28fu);
    EXPECT_EQ(banner.alpha, alpha);
    EXPECT_EQ(banner.last, 30u);
    ASSERT_EQ(views.size(), 2u);
    EXPECT_TRUE(views[1].shown);
    EXPECT_EQ(views[1].image, "Data/Interface/lorencia.tga");
    EXPECT_EQ(views[1].name, data.text->Text(Client::Maps::MapNameText(Client::Maps::MapId{0})));
    EXPECT_EQ(views[1].opacity, alpha);
    EXPECT_EQ(views[1].left, 429.0f);
    EXPECT_EQ(views[1].top, 352.00003f);
}

TEST_F(GameHudTest, TheTwelfthChildDrawsTheChatBubbles)
{
    Client::Kernel::ActorState& owner = world.Actors()[4];
    owner.alive = true;
    owner.seen = true;
    owner.boundsTop = 120.0f;
    Client::Chat::ChatBubble& bubble = world.States().chat.bubbles[0];
    bubble.name = "Tero";
    bubble.nameTime = 100;
    bubble.owner = 4;

    const auto cut = Hud();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5a90be"), std::string::npos) << cut.Error();

    // The view leaves the eye at (x, y, 1): the owner at the origin goes to the center.
    Client::Kernel::GameProjection flat;
    flat.view = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    flat.horizontalScale = 1.0f;
    flat.verticalScale = 1.0f;
    flat.centerX = 320;
    flat.centerY = 240;
    flat.screenWidth = 640;
    flat.screenHeight = 480;
    projection = &flat;
    text.texts.clear();
    const auto drawn = Hud();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shownBubbles.bubbles.size(), 1u);
    ASSERT_EQ(shownBubbles.bubbles[0].lines.size(), 1u);
    EXPECT_EQ(shownBubbles.bubbles[0].lines[0].text, "Tero");
    EXPECT_EQ(bubble.x, 320 - 27 / 2);
    EXPECT_EQ(bubble.y, 240 - 0x24);
    EXPECT_EQ(world.Hud().durabilityWarning, 0);
}

// 13. 0x451c20: the personal shop signs, after the bubbles and with the same projection (without it, a sign stops).
// Without the inventory, 0x5bb8d0 draws no rand(): the count is the base state's. In Lorencia and Devias.
TEST_F(GameHudTest, TheThirteenthChildDrawsTheShopSigns)
{
    const std::optional<std::string_view> header = data.text->Text(1104);
    ASSERT_TRUE(header.has_value());
    const int headerWidth = static_cast<int>(header->size()) * 6;
    Client::Kernel::GameProjection flat;
    flat.view = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    flat.horizontalScale = 1.0f;
    flat.verticalScale = 1.0f;
    flat.centerX = 320;
    flat.centerY = 240;
    flat.screenWidth = 640;
    flat.screenHeight = 480;
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        Client::Kernel::ActorState& owner = world.Actors()[4];
        owner.alive = true;
        owner.seen = true;
        owner.boundsTop = 120.0f;
        world.PersonalShop().titles.emplace(
            4, Client::Kernel::ShopTitle{.key = 0x234, .name = "Brezal", .title = "Arcos"});
        projection = nullptr;
        const auto cut = Hud();
        ASSERT_FALSE(cut.HasValue());
        EXPECT_NE(cut.Error().find("0x452146"), std::string::npos) << cut.Error();

        projection = &flat;
        text.texts.clear();
        CrtRandom before = random;
        const auto drawn = Hud();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), Advanced(before, HudBaseDraws).State());
        ASSERT_EQ(shownSigns.signs.size(), 1u);
        const auto& rows = shownSigns.signs[0].rows;
        ASSERT_EQ(rows.size(), 3u);
        // The width is that of text 1104 plus the name; 36 rows above the projected point.
        const int x = 320 - (headerWidth + 36) / 2;
        EXPECT_EQ(rows[0].text, *header);
        EXPECT_EQ(rows[0].left, x);
        EXPECT_EQ(rows[0].top, 240 - 36);
        EXPECT_EQ(rows[1].text, "Brezal");
        EXPECT_EQ(rows[1].left, x + headerWidth);
        EXPECT_EQ(rows[2].text, "Arcos");
        EXPECT_EQ(rows[2].top, 240 - 36 + 12);
        EXPECT_EQ(world.PersonalShop().signBlink, 1);
    }
}

// 5. 0x42a4d0: the queue's health bars, with the world pass's projection (without it, a bar stops). Each frame draws
// the half rounded up and leaves the rest.
TEST_F(GameHudTest, TheFifthChildDrawsHalfTheHealthBars)
{
    std::deque<Client::Kernel::QueuedHealthBar>& bars = world.HealthBars();
    for (std::uint8_t stage = 0; stage < 3; ++stage)
        bars.push_back(Client::Kernel::QueuedHealthBar{.position = {0.0f, 0.0f, 0.0f}, .fill = stage});

    const auto cut = Hud();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x42a529"), std::string::npos) << cut.Error();
    EXPECT_EQ(bars.size(), 3u);

    Client::Kernel::GameProjection flat;
    flat.view = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    flat.horizontalScale = 1.0f;
    flat.verticalScale = 1.0f;
    flat.centerX = 320;
    flat.centerY = 240;
    flat.screenWidth = 640;
    flat.screenHeight = 480;
    projection = &flat;
    const auto drawn = Hud();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(bars.size(), 1u);
    EXPECT_EQ(bars.front().fill, 2);
}

// Devil Square has its event object, but its method +4 is a ret (0x40bdb0) and the countdown (0x40bab0) exits with +8
// at 0: the HUD goes on.
TEST_F(GameHudTest, TheEventObjectsWithoutTheirPacketsDrawNothing)
{
    for (const auto& [map, kind] : {std::pair{9, Client::Events::EventMapKind::DevilSquare},
                                    std::pair{11, Client::Events::EventMapKind::BloodCastle},
                                    std::pair{18, Client::Events::EventMapKind::ChaosCastle}})
    {
        SCOPED_TRACE(map);
        world.CurrentMap() = Client::Maps::MapId{static_cast<std::int32_t>(map)};
        world.States().events.eventObject = Client::Events::EventMapObject{.kind = kind};
        const auto drawn = Hud();
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }
}

// CL9 milestone 11, method +4 (0x40c2d0, 0x405090) in the HUD, with the Data's Text.bmd: the points (864 or 1161), 865
// and the time in column 570. Chaos Castle chooses the trap area (0x6c634c) by +0x20. Outside their maps (Lorencia,
// Devias) it does not draw.
TEST_F(GameHudTest, TheCastleObjectsDrawTheirPointsAndTime)
{
    struct Case
    {
        std::int32_t map;
        Client::Events::EventMapKind kind;
        std::uint8_t state;
        std::size_t points;
        bool draws;
    };
    for (const Case& probe : {Case{11, Client::Events::EventMapKind::BloodCastle, 1, 864, true},
                              Case{23, Client::Events::EventMapKind::ChaosCastle, 7, 1161, true},
                              Case{0, Client::Events::EventMapKind::BloodCastle, 1, 864, false},
                              Case{2, Client::Events::EventMapKind::ChaosCastle, 7, 1161, false}})
    {
        SCOPED_TRACE(probe.map);
        const std::optional<std::string_view> format = Client::Ui::TextAt(&*data.text, probe.points);
        ASSERT_TRUE(format.has_value());
        const auto points = Client::Crt::FormatOriginal(Client::Crt::FormatFunction::Wsprintf, *format,
                                                        std::vector<Client::Crt::FormatArgument>{42, 70}, "test");
        ASSERT_TRUE(points.HasValue()) << points.Error();
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{probe.map};
        world.States().events.eventObject =
            Client::Events::EventMapObject{.kind = probe.kind, .field10 = probe.state, .field14 = {900, 1000, 70, 42}};
        world.States().events.noticePorts = &eventNoticePorts;
        shownPoints.reset();
        const auto drawn = Hud();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        if (!probe.draws)
        {
            EXPECT_FALSE(shownPoints.has_value());
            EXPECT_EQ(world.States().events.chaosCastleArea, 0xff);
            continue;
        }
        ASSERT_TRUE(shownPoints.has_value());
        EXPECT_EQ(shownPoints->points, points.Value());
        EXPECT_EQ(shownPoints->titleTop, 357);
        EXPECT_EQ(shownPoints->time, " 16 : 40");
        EXPECT_EQ(shownPoints->timeTop, 367);
        const bool writes = probe.kind == Client::Events::EventMapKind::ChaosCastle;
        EXPECT_EQ(world.States().events.chaosCastleArea, writes ? 0 : 0xff);
    }
}

// CL9 milestone 11, 0x40bab0: with +8 from 1 to 14, the entry text with the seconds left of 30 since +0xc
// (GetTickCount), in 0xffff8080 over 0x80000000 (its place, (10, 0x174), is the document's). Chaos Castle's 12 takes
// the 828 (not the 825). Expired, the original's frame turns off +8. In Lorencia, Devias and the event maps.
TEST_F(GameHudTest, TheEventCountdownDrawsTheSecondsLeftAndExpires)
{
    const std::optional<std::string_view> format = Client::Ui::TextAt(&*data.text, 828);
    const std::optional<std::string_view> name = Client::Ui::TextAt(&*data.text, 1147);
    ASSERT_TRUE(format && name);
    const std::vector<Client::Crt::FormatArgument> arguments{Client::Crt::TextArgument{.index = 1147, .text = *name},
                                                             18};
    const auto expected =
        Client::Crt::FormatOriginal(Client::Crt::FormatFunction::Wsprintf, *format, arguments, "test");
    ASSERT_TRUE(expected.HasValue()) << expected.Error();
    for (const std::int32_t map : {0, 2, 9, 11, 18})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.States().events.eventObject = Client::Events::EventMapObject{.field08 = 12, .field0c = 1000};
        tickCount = 1000 + 12345;
        world.States().events.noticePorts = &eventNoticePorts;
        shownCountdown.reset();
        ASSERT_TRUE(Hud().HasValue());
        ASSERT_TRUE(shownCountdown.has_value());
        EXPECT_EQ(shownCountdown->text, expected.Value());
        EXPECT_EQ(countdownColors.text, PackedColor{0xffff8080u});
        EXPECT_EQ(countdownColors.background, PackedColor{0x80000000u});

        tickCount = 1000 + 30001;
        ASSERT_TRUE(Hud().HasValue());
        EXPECT_EQ(world.States().events.eventObject->field08, 0);
    }
}

// CL9 milestone 11, 0x4365c0: child 21. With the Crywolf notice (0x6c73d1) at 1, which the BD 00 with stage 5 sets
// (0x42fec8), the HUD draws the banner 0x6c0 (0x6b6 + 0x6c73dc) and the rank table on any map; with −1, nothing.
TEST_F(GameHudTest, TheCrywolfNoticeIsDrawnOnAnyMap)
{
    for (const std::int32_t map : {0, 2, 34})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        std::optional<Client::Events::Crywolf::CrywolfView> shown;
        const Client::Events::Crywolf::CrywolfPorts recording{
            .show = [&shown](Client::Events::Crywolf::CrywolfLayer /*layer*/,
                             const Client::Events::Crywolf::CrywolfViews& views)
            {
                if (views.state != nullptr)
                    shown = *views.state;
                return false;
            }};
        world.States().events.crywolfPorts = &recording;
        sprites.Begin(Screen640);
        ASSERT_EQ(world.Crywolf().ui.message, -1);
        const auto quiet = Hud();
        ASSERT_TRUE(quiet.HasValue()) << quiet.Error();
        EXPECT_FALSE(shown.has_value() && shown->noticeShown);
        sprites.Begin(Screen640);
        world.Crywolf().ui.message = 1;
        const auto drawn = Hud();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        world.States().events.crywolfPorts = nullptr;
        ASSERT_TRUE(shown.has_value());
        EXPECT_TRUE(shown->noticeShown);
        EXPECT_EQ(shown->banner, 0x6c0 - 0x6b6);
        EXPECT_EQ(world.Crywolf().ui.dword6c73d8, 2);
    }
}

// 0x5ac2d0: the 24 × 24 square at (x − 2, y − 2) of the cursor its table chooses.
TEST_F(GameHudTest, TheCursorPicksItsKind)
{
    using Client::Ui::CursorKind;
    mouse = {100, 200};
    const auto kindOf = [this]() -> std::optional<CursorKind>
    {
        sprites.Begin(Screen640);
        const auto cursor = Cursor();
        if (!cursor.HasValue())
            return std::nullopt;
        EXPECT_EQ(cursor.Value().left, 98.0f);
        EXPECT_EQ(cursor.Value().top, 198.0f);
        return cursor.Value().kind;
    };
    EXPECT_EQ(kindOf(), CursorKind::Normal);
    leftDown = true;
    EXPECT_EQ(kindOf(), CursorKind::Pressed);
    world.Hud().pushCursor = 1;
    EXPECT_EQ(kindOf(), CursorKind::DoNotMove);
    world.Panels().repairMode = 1;
    EXPECT_EQ(kindOf(), CursorKind::Repair);
    world.Panels().delegated.commands = 1;
    EXPECT_EQ(kindOf(), CursorKind::Commands);
    Hero().safeZone = 1;
    world.SelectedTargets()[2] = 3;
    EXPECT_EQ(kindOf(), CursorKind::Commands) << "en la zona segura, el personaje elegido no cambia el cursor";
    world.SelectedTargets()[0] = 7;
    EXPECT_EQ(kindOf(), CursorKind::PickUp);
    world.Dialogs().current = 0x6e;
    EXPECT_EQ(kindOf(), CursorKind::Normal);
}

// MuRet: with the options panel open, the plain cursor, as with dialog 0x93 it replaces: an NPC or a monster behind
// the panel does not change it.
TEST_F(GameHudTest, TheOptionsPanelKeepsThePlainCursor)
{
    mouse = {100, 200};
    world.SelectedTargets()[1] = 4;
    world.Dialogs().optionsPanel = true;
    sprites.Begin(Screen640);
    const auto cursor = Cursor();
    ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
    EXPECT_EQ(cursor.Value().kind, Client::Ui::CursorKind::Normal);
}

// The talk one (6) animates its quarters with ftol(T · 0.01) % 6. The 0.01 is a float (0x6b88d4) a bit below 0.01, so
// with T = 100 it is still frame 0.
TEST_F(GameHudTest, TheTalkCursorWalksItsSixFrames)
{
    world.SelectedTargets()[1] = 4;
    for (const auto& [clock, frame] :
         {std::pair{0.0f, 0}, std::pair{100.0f, 0}, std::pair{150.0f, 1}, std::pair{250.0f, 2}, std::pair{350.0f, 3},
          std::pair{450.0f, 4}, std::pair{550.0f, 5}, std::pair{650.0f, 0}})
    {
        SCOPED_TRACE(clock);
        worldClock = clock;
        sprites.Begin(Screen640);
        const auto cursor = Cursor();
        ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
        EXPECT_EQ(cursor.Value().kind, Client::Ui::CursorKind::Talk);
        EXPECT_EQ(cursor.Value().talkFrame, frame);
    }
}

// With repair mode 2, the 7 turned by the sign of sin(T · 0.02): 45° at (x + 5, y + 18) or straight at (x + 10,
// y + 10), centered there.
TEST_F(GameHudTest, TheRepairCursorTurnsWithTheClock)
{
    using Client::Ui::CursorKind;
    world.Panels().repairMode = 2;
    mouse = {100, 200};
    for (const auto& [clock, kind, x, y] : {std::tuple{0.0f, CursorKind::RepairTurned, 105.0f, 218.0f},
                                            std::tuple{100.0f, CursorKind::RepairUpright, 110.0f, 210.0f}})
    {
        SCOPED_TRACE(clock);
        worldClock = clock;
        sprites.Begin(Screen640);
        const auto cursor = Cursor();
        ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
        EXPECT_EQ(cursor.Value().kind, kind);
        EXPECT_EQ(cursor.Value().left, x);
        EXPECT_EQ(cursor.Value().top, y);
    }
}

// MuRet: on a screen wider than 4:3 the cursors stay square (Emanuel, 2026-12-11): their width and the x of their
// place around the mouse shrink by (H / 480) / (W / 640), 0.75 at 1920 × 1080, so 24 units are 54 pixels both ways.
TEST_F(GameHudTest, OnAWideScreenTheCursorsStaySquare)
{
    constexpr Client::Core::PixelSize Screen1080{1920, 1080};
    mouse = {100, 200};
    sprites.Begin(Screen1080);
    const auto plain = Cursor();
    ASSERT_TRUE(plain.HasValue()) << plain.Error();
    EXPECT_EQ(plain.Value().left, 98.5f);
    EXPECT_EQ(plain.Value().width, 18.0f);
    world.Panels().repairMode = 2;
    worldClock = 100.0f;
    sprites.Begin(Screen1080);
    const auto turned = Cursor();
    ASSERT_TRUE(turned.HasValue()) << turned.Error();
    EXPECT_EQ(turned.Value().left, 107.5f);
    EXPECT_EQ(turned.Value().width, 18.0f);
}

// 0x5ac413..0x5ac51b: after the floor item's and the NPC's, the chosen object (0x6c8e34) draws CursorLeanAgainst (8)
// for Lorencia's 0x85, the Dungeon's 0x3c, Devias' 0x5b and Noria's 0x26, and CursorSitDown (9) for any other, Atlans'
// 0x27 too, at (x − 2, y − 2).
TEST_F(GameHudTest, TheChosenObjectDrawsTheLeanOrTheSitCursor)
{
    using Client::Ui::CursorKind;
    mouse = {100, 200};
    Client::Kernel::WorldMap& map = world.Map();
    map.objects.resize(2);
    map.objects[1].identity = 7;
    map.registrations.entries[4] = {.active = 1, .object = 7};
    world.SelectedTargets()[3] = 4;
    struct Case
    {
        std::int32_t map;
        std::int16_t type;
        CursorKind kind;
    };
    constexpr CursorKind Lean = CursorKind::Lean;
    constexpr CursorKind Sit = CursorKind::Sit;
    for (const Case object :
         {Case{0, 0x85, Lean}, Case{1, 0x3c, Lean}, Case{2, 0x5b, Lean}, Case{3, 0x26, Lean}, Case{0, 0x3c, Sit},
          Case{1, 0x85, Sit}, Case{3, 8, Sit}, Case{7, 0x27, Sit}, Case{30, 0x4d, Sit}})
    {
        world.CurrentMap() = Client::Maps::MapId{object.map};
        map.objects[1].type = object.type;
        sprites.Begin(Screen640);
        const auto cursor = Cursor();
        ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
        EXPECT_EQ(cursor.Value().kind, object.kind) << object.map << " " << object.type;
        EXPECT_EQ(cursor.Value().left, 98.0f);
        EXPECT_EQ(cursor.Value().top, 198.0f);
    }

    world.SelectedTargets()[1] = 3;
    sprites.Begin(Screen640);
    const auto cursor = Cursor();
    ASSERT_TRUE(cursor.HasValue()) << cursor.Error();
    EXPECT_EQ(cursor.Value().kind, CursorKind::Talk) << "the NPC's cursor goes first";
}

// An entry whose object is not among the map's cuts with 0x5ac42d's address.
TEST_F(GameHudTest, AnEntryWithoutItsObjectCuts)
{
    world.Map().registrations.entries[4] = {.active = 1, .object = 7};
    world.SelectedTargets()[3] = 4;
    const auto cursor = Cursor();
    ASSERT_FALSE(cursor.HasValue());
    EXPECT_NE(cursor.Error().find("0x5ac42d"), std::string::npos) << cursor.Error();
}

// CL9 milestone 3, 0x5ac53c..0x5ac60b: outside the safe zone, the attackable chosen one (0x558bb0) with the mouse
// outside the UI draws the attack one (4, or 0x68d in the 30); the one that cannot be attacked, the normal one (2).
TEST_F(GameHudTest, TheAttackCursorFollowsWhetherTheChosenCanBeAttacked)
{
    using Client::Ui::CursorKind;
    Hero().safeZone = 0;
    auto& chosen = world.Actors()[7];
    world.SelectedTargets()[2] = 7;
    struct Case
    {
        std::int32_t map;
        std::uint8_t object;
        bool control;
        CursorKind kind;
    };
    constexpr std::array<Case, 6> Cases{{{0, 2, false, CursorKind::Attack},
                                         {2, 2, false, CursorKind::Attack},
                                         {30, 2, false, CursorKind::SiegeAttack},
                                         {0, 1, false, CursorKind::Normal},
                                         {2, 1, true, CursorKind::Attack},
                                         {0, 3, true, CursorKind::Normal}}};
    const auto kindShown = [this]() -> std::optional<CursorKind>
    {
        sprites.Begin(Screen640);
        const auto cursor = Cursor();
        if (!cursor.HasValue())
            return std::nullopt;
        return cursor.Value().kind;
    };
    for (const Case& test : Cases)
    {
        SCOPED_TRACE(test.map);
        world.CurrentMap() = Client::Maps::MapId{test.map};
        chosen.kind = test.object;
        controlDown = test.control;
        EXPECT_EQ(kindShown(), test.kind);
    }
    // The mouse over the UI does not attack.
    world.CurrentMap() = Client::Maps::MapId{0};
    chosen.kind = 2;
    world.GameUi().mouseOnUi = 1;
    EXPECT_EQ(kindShown(), CursorKind::Normal);
}

// 6. 0x5a6600 (from 0x42a735): the mouse over a status icon draws its help in the tooltip box, at (x + 10, 0x1d), with
// the own record and the icon's Skill.bmd entry opened around it (3848 and 60 rand()). The 0xcc writes three texts
// and leaves the colors of the 3 and the 4 (Q-C597).
TEST_F(GameHudTest, TheMouseOverAStatusIconShowsItsHelp)
{
    Hero().flags78 = 0x10000;
    Client::Tooltips::TooltipLines& lines = world.Hud().tooltip;
    lines.colors[3] = Client::Tooltips::TooltipNote;
    const CrtRandom before = random;
    mouse = {320, 300};
    ASSERT_TRUE(Hud().HasValue());
    CrtRandom away = random;
    for (std::uint32_t i = 0; i < OwnRecordCloseRandoms + Client::Tables::SkillRecordSize; ++i)
        static_cast<void>(away.Next());

    random = before;
    sprites.Begin(Screen640);
    mouse = {190, 10};
    const auto drawn = Hud();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(random.State(), away.State());
    EXPECT_EQ(world.OwnRecordDepth(), 0);
    const auto record = data.skills->Record(0xcc);
    ASSERT_TRUE(record.has_value());
    std::string name;
    for (const std::byte value : *record)
    {
        if (value == std::byte{0})
            break;
        name.push_back(static_cast<char>(std::to_integer<unsigned char>(value)));
    }
    EXPECT_EQ(lines.text[0], "\n");
    ASSERT_FALSE(name.empty());
    EXPECT_EQ(lines.text[1], name);
    EXPECT_EQ(lines.colors[1], Client::Tooltips::TooltipOption);
    EXPECT_EQ(lines.bold[1], 1);
    EXPECT_EQ(lines.text[2], "\n");
    const std::array<std::size_t, 3> texts{1638, 1639, 1472};
    for (std::size_t i = 0; i < texts.size(); ++i)
    {
        const std::optional<std::string_view> help = Client::Ui::TextAt(&*data.text, texts[i]);
        ASSERT_TRUE(help.has_value());
        EXPECT_EQ(lines.text[3 + i], Client::Crt::Sprintf(*help)) << i;
    }
    EXPECT_EQ(lines.colors[3], Client::Tooltips::TooltipNote);
    EXPECT_EQ(lines.colors[5], Client::Tooltips::TooltipWhite);
    EXPECT_EQ(lines.text[6], "\n");
    // The box: the name and the three texts.
    ASSERT_EQ(kept.views.size(), 1u);
    EXPECT_EQ(kept.views[0].source, Client::Ui::TooltipSource::Status);
    const std::vector<Client::Tests::ViewText> shown = Client::Tests::TextsOf(kept);
    ASSERT_EQ(shown.size(), 4u);
    EXPECT_EQ(shown[0].text, Client::Tests::OfRecordedBytes(name));
    EXPECT_EQ(shown[0].kind, Client::Ui::TooltipKind::Option);
    for (std::size_t i = 0; i < texts.size(); ++i)
        EXPECT_EQ(shown[1 + i].text, lines.text[3 + i]) << i;
    EXPECT_EQ(shown[1].kind, Client::Ui::TooltipKind::Note);
}

// 0x5a6600 with an icon without text in the table of 0x5a69fc (the 0x35): line 3 keeps what it had, in white
// (Q-C597).
TEST_F(GameHudTest, AStatusIconWithoutTextKeepsTheThirdLine)
{
    Hero().flags78 = 0x400;
    Client::Tooltips::TooltipLines& lines = world.Hud().tooltip;
    lines.text[3] = "previo";
    lines.colors[3] = Client::Tooltips::TooltipMissing;
    mouse = {190, 10};
    const auto drawn = Hud();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(lines.text[3], "previo");
    EXPECT_EQ(lines.colors[3], Client::Tooltips::TooltipWhite);
    EXPECT_EQ(lines.text[4], "\n");
    // The name of Skill.bmd's entry 0x35 is empty: the box measures up to line 1 and writes nothing.
    EXPECT_EQ(lines.text[1], "");
    ASSERT_EQ(kept.views.size(), 1u);
    EXPECT_TRUE(kept.views[0].lines.empty());
    EXPECT_TRUE(text.texts.empty());
}
// 0x5a9ddb: the bottom bar fills the friend and letter icons (0x4a5120) with the window list, after the slots and
// before the commands button. With a chat waiting, a new letter and an unread one, without the friends one: the man and
// the letter, on the first fill (lit). No rand(). In Lorencia and in Devias.
TEST_F(GameHudTest, TheMainBarFillsTheFriendAndLetterIcons)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        Client::Ui::OldWindowManager& windows = world.OldWindows();
        windows.windowList.list.waiting.push_back(7);
        windows.windowList.list.newLetter = 1;
        Client::Ui::AddALetter(windows.letterModel, 3, "Tordo", "Asado", "2026/11/13", "21:30", 0);
        sprites.Begin(Screen640);
        const CrtRandom expected = Advanced(random, HudBaseDraws);
        std::vector<Client::Ui::FriendIconsView> shown;
        const Client::Hud::FriendIconsPorts icons{.show = [&shown](const Client::Ui::FriendIconsView& view)
                                                  { shown.push_back(view); }};
        friendIcons = &icons;

        const auto drawn = Hud();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), expected.State());
        // One fill per frame, at the window list's place, on the first (lit) draw: the man and the new letter, and
        // without the friends window (so no pushed button).
        ASSERT_EQ(shown.size(), 1u);
        EXPECT_EQ(shown[0].left, 582);
        EXPECT_EQ(shown[0].top, 435);
        EXPECT_EQ(shown[0].width, 52);
        EXPECT_EQ(shown[0].height, 18);
        EXPECT_FALSE(shown[0].friendsOpen);
        EXPECT_TRUE(shown[0].manLit);
        EXPECT_TRUE(shown[0].letterShown);
        EXPECT_EQ(windows.windowList.list.barBlink, 1);
    }
}

constexpr std::array<std::string_view, 4> LayerNames{"Fondo", "Medidores", "Barra", "Frente"};

// Where a part of the frame lies in the batch: from its first vertex to the end of its last one.
struct BatchSpan
{
    std::size_t first = 0;
    std::size_t end = 0;
};

// The span of the batch quads of `slots`; none if there are none.
std::optional<BatchSpan> SpanOfSlots(const SpriteBatch& sprites, std::initializer_list<std::uint16_t> slots)
{
    std::optional<BatchSpan> span;
    for (const DrawnQuad& quad : QuadsOf(sprites))
    {
        if (!quad.slot || std::ranges::find(slots, *quad.slot) == slots.end())
            continue;
        if (!span)
            span = BatchSpan{.first = quad.vertex};
        span->end = quad.vertex + 6;
    }
    return span;
}

// 16 and 17: the siege's battle clock is in the batch already when the chat log's document takes its turn.
TEST_F(GameHudTest, TheChatLogIsShownAfterTheBattleClock)
{
    world.CurrentMap() = Client::Maps::CastleSiegeMap;
    world.CastleFlags().siegeActive = true;
    bool clockBefore = false;
    world.States().chat.ports.show =
        [&clockBefore, this](Client::Chat::ChatLayer layer, const Client::Chat::ChatViews& /*views*/)
    {
        if (layer == Client::Chat::ChatLayer::Log)
            clockBefore = siegeShown.clock;
    };
    KeepTheSiegeViews();

    const auto drawn = Hud();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_TRUE(clockBefore);
}

// 0x5a9290, 0x5a8cc0 and 0x5a9630 (bar Task 7): the bar's layers come in their order, each at the point of the frame
// where the ported drawing was, between the same neighbors: the back (20) before the Crywolf interface (21) and the
// chat input (22), the meters (23 and 24) before the siege's battle skill (25) and the UI's 3D items (27), the bar
// under the friends' icons and the front (29) over them, and the keypad (30) after it. Every neighbor draws: the
// Crywolf notice, the chat box, the battle skill, a potion on the quick slots, the friends' icons and the keypad.
TEST_F(GameHudTest, TheBarIsDrawnAtItsFourPoints)
{
    world.Crywolf().ui.message = 1;
    world.GameUi().chatOpen = true;
    world.CastleFlags().siegeActive = true;
    Hero().byte360 = 6;
    Hero().guildStatus = 0x80;
    Hero().word1f2 = 0;
    Hero().byte371 = 0x46;
    PutPotion(0, 0x1c00, 1);
    Client::Ui::OldWindowManager& windows = world.OldWindows();
    windows.windowList.list.waiting.push_back(7);
    windows.windowList.list.newLetter = 1;
    Client::Ui::AddALetter(windows.letterModel, 3, "Tordo", "Asado", "2026/11/13", "21:30", 0);
    world.GameUi().field78abb20 = 1;
    // Each layer shown and the UI's 3D pass opened, with the batch's vertices then.
    std::vector<std::pair<std::string_view, std::size_t>> points;
    const Client::Hud::BarPorts recording{
        .inZone = [](std::string_view /*zone*/, int /*index*/) { return false; },
        .show = [&points, this](Client::Hud::BarLayer layer, const Client::Hud::BarView& /*view*/)
        { points.emplace_back(LayerNames.at(static_cast<std::size_t>(layer)), sprites.Vertices().size()); }};
    ports = &recording;
    world.States().chat.ports.show =
        [&points, this](Client::Chat::ChatLayer layer, const Client::Chat::ChatViews& /*views*/)
    {
        if (layer == Client::Chat::ChatLayer::Input)
            points.emplace_back("chat input", sprites.Vertices().size());
    };
    const Client::Events::Crywolf::CrywolfPorts crywolfRecording{
        .show = [&points, this](Client::Events::Crywolf::CrywolfLayer /*layer*/,
                                const Client::Events::Crywolf::CrywolfViews& /*views*/)
        {
            points.emplace_back("Crywolf interface", sprites.Vertices().size());
            return false;
        }};
    world.States().events.crywolfPorts = &crywolfRecording;
    // The friends' icons are handed to their port between the bar's layers; the batch holds its place there.
    const Client::Hud::FriendIconsPorts iconsRecording{
        .show = [&points, this](const Client::Ui::FriendIconsView& /*view*/)
        { points.emplace_back("icons", sprites.Vertices().size()); }};
    friendIcons = &iconsRecording;
    // And the keypad's, of stage 30.
    world.States().keypadPorts.show = [&points, this](const Client::Warehouse::KeypadView&)
    {
        points.emplace_back("keypad", sprites.Vertices().size());
        return std::optional<Client::Kernel::KeypadLayout>{};
    };
    KeepTheSiegeViews(
        [&points, this](Client::CastleSiege::SiegeLayer layer)
        {
            if (layer == Client::CastleSiege::SiegeLayer::Skill && siegeShown.skill)
                points.emplace_back("battle skill", sprites.Vertices().size());
        });
    const Client::Tests::TriangleModels models;
    Client::Render::ModelBatch batch;
    Client::Kernel::PoseBuffer pose;
    const Client::Actors::Drawing::ItemDrawContext items;
    const auto pass = Client::Items::MakeUiItemPass(Screen640);
    ASSERT_TRUE(pass.HasValue()) << pass.Error();
    Client::Items::UiItemResources resources{.batch = batch,
                                             .models = models,
                                             .poseCarry = pose,
                                             .itemContext = items,
                                             .flushSprites = [&points, this]
                                             { points.emplace_back("3D items", sprites.Vertices().size()); },
                                             .pass = pass.Value()};
    uiItems = &resources;

    const auto drawn = Hud();
    world.States().events.crywolfPorts = nullptr;

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const std::vector<std::pair<std::string_view, std::size_t>> expected{{"Fondo", 0},        {"Crywolf interface", 0},
                                                                         {"chat input", 0},   {"Medidores", 0},
                                                                         {"battle skill", 0}, {"3D items", 0},
                                                                         {"Barra", 0},        {"icons", 0},
                                                                         {"Frente", 0},       {"keypad", 0}};
    ASSERT_TRUE(std::ranges::equal(points, expected, {}, &std::pair<std::string_view, std::size_t>::first,
                                   &std::pair<std::string_view, std::size_t>::first))
        << ::testing::PrintToString(points);
    const auto at = [&points](std::string_view name)
    {
        const auto point = std::ranges::find(points, name, &std::pair<std::string_view, std::size_t>::first);
        return std::optional<BatchSpan>{BatchSpan{.first = point->second, .end = point->second}};
    };
    const std::vector<std::pair<std::string_view, std::optional<BatchSpan>>> frame{
        {"Fondo", at("Fondo")},
        {"Crywolf interface", at("Crywolf interface")},
        {"chat input", at("chat input")},
        {"Medidores", at("Medidores")},
        {"battle skill", at("battle skill")},
        {"3D items", at("3D items")},
        {"Barra", at("Barra")},
        {"friends' icons", at("icons")},
        {"Frente", at("Frente")},
        {"keypad", at("keypad")}};
    for (std::size_t part = 0; part < frame.size(); ++part)
    {
        const auto& [name, span] = frame[part];
        ASSERT_TRUE(span.has_value()) << name << " draws nothing";
        if (part > 0)
        {
            EXPECT_LE(frame[part - 1].second->end, span->first) << frame[part - 1].first << " before " << name;
        }
    }
}

// The friends' icons (0x4a5120) are handed to their port once a frame, between the bar's layers (29): the point the
// document draws them at. The HUD draws none of them itself.
TEST_F(GameHudTest, TheFriendIconsGoToTheirPortOnceBetweenBarraAndFrente)
{
    Client::Ui::OldWindowManager& windows = world.OldWindows();
    windows.windowList.list.waiting.push_back(7);
    windows.windowList.list.newLetter = 1;
    Client::Ui::AddALetter(windows.letterModel, 3, "Tordo", "Asado", "2026/11/13", "21:30", 0);
    std::vector<std::string> events;
    const Client::Hud::BarPorts bar{.inZone = [](std::string_view /*zone*/, int /*index*/) { return false; },
                                    .show = [&events](Client::Hud::BarLayer layer, const Client::Hud::BarView& /*view*/)
                                    { events.emplace_back(LayerNames.at(static_cast<std::size_t>(layer))); }};
    const Client::Hud::FriendIconsPorts icons{.show = [&events](const Client::Ui::FriendIconsView& /*view*/)
                                              { events.emplace_back("icons"); }};
    ports = &bar;
    friendIcons = &icons;

    const auto drawn = Hud();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const std::vector<std::string> expected{"Fondo", "Medidores", "Barra", "icons", "Frente"};
    EXPECT_EQ(events, expected);
    EXPECT_FALSE(SpanOfSlots(sprites, {0x64e, 0x64d}).has_value()) << "the HUD drew the icons itself too";
}

// 4. 0x5a6fc0 with the object of 0x5767924 (the B2 20, milestone 13): the hero's two cells with their accesses and,
// inside the zone (X 150..200, Y 180..230), one line per half with +6 nonzero at (0, 150 + 15 · half). It does not
// look at the map. The names are made up.
std::array<std::uint8_t, Client::CastleSiege::SwitchHoldersSize> SwitchHolders()
{
    std::array<std::uint8_t, Client::CastleSiege::SwitchHoldersSize> holders{};
    const auto put = [&holders](std::size_t at, std::string_view text)
    {
        for (std::size_t i = 0; i < text.size(); ++i)
            holders.at(at + i) = static_cast<std::uint8_t>(text[i]);
    };
    holders[6] = 1;
    holders[7] = 2;
    put(8, "Robles");
    put(0x10, "Garza");
    holders[0x1b + 6] = 1;
    holders[0x1b + 7] = 4;
    put(0x1b + 8, "Pinos");
    put(0x1b + 0x10, "Tero");
    return holders;
}

TEST_F(GameHudTest, TheSwitchHoldersDrawOneLinePerShownHalfInsideTheZone)
{
    const auto title = data.text->Text(1981);
    ASSERT_TRUE(title.has_value());
    for (const std::int32_t map : {0, 2, 30})
    {
        SCOPED_TRACE(map);
        Client::Tests::ResetStates(world);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.States().castleSiege.castleSiegeInfo = SwitchHolders();
        Hero().cellX = 150;
        Hero().cellY = 230;
        // Bit 0x80000 with side 2 of the first half: with the name; the second (4 without 0x800000), without it.
        Hero().flags78 = 0x80000;
        siegeShown = {};
        KeepTheSiegeViews();
        random = CrtRandom(Seed);
        const CrtRandom expected = Advanced(random, HudBaseDraws + 2 * SmallLogicalCloseRandoms);

        const auto drawn = Hud();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(Hero().cellXAccesses, 0);
        EXPECT_EQ(Hero().cellYAccesses, 0);
        const auto& lines = siegeShown.holders.lines;
        ASSERT_TRUE(lines[0].shown);
        ASSERT_TRUE(lines[1].shown);
        EXPECT_EQ(lines[0].text, std::string(*title) + "1 / Robles / Garza");
        EXPECT_EQ(lines[1].text, std::string(*title) + "2 / Pinos");
        EXPECT_TRUE(world.States().castleSiege.castleSiegeInfo.has_value());
    }
}

// The other two pairs of bit and side, and a half with +6 at 0, which is not drawn.
TEST_F(GameHudTest, TheSwitchHoldersMatchEachSideWithItsFlag)
{
    world.States().castleSiege.castleSiegeInfo = SwitchHolders();
    auto& holders = *world.States().castleSiege.castleSiegeInfo;
    holders[6] = 0;
    Hero().cellX = 200;
    Hero().cellY = 180;
    Hero().flags78 = 0x800000;
    const auto title = data.text->Text(1981);
    ASSERT_TRUE(title.has_value());
    KeepTheSiegeViews();
    const auto utf8 = [&title](std::string_view line) { return std::string(*title) + std::string(line); };
    const auto& lines = siegeShown.holders.lines;
    ASSERT_TRUE(Hud().HasValue());
    EXPECT_FALSE(lines[0].shown);
    ASSERT_TRUE(lines[1].shown);
    EXPECT_EQ(lines[1].text, utf8("2 / Pinos / Tero"));

    holders[6] = 1;
    holders[7] = 3;
    Hero().flags78 = 0x400000;
    ASSERT_TRUE(Hud().HasValue());
    ASSERT_TRUE(lines[0].shown);
    ASSERT_TRUE(lines[1].shown);
    EXPECT_EQ(lines[0].text, utf8("1 / Robles / Garza"));
    EXPECT_EQ(lines[1].text, utf8("2 / Pinos"));
}

// Outside the zone, 0x4e05f0 frees the object after the two accesses.
TEST_F(GameHudTest, TheSwitchHoldersAreFreedOutsideTheZone)
{
    for (const auto& [x, y] :
         std::array<std::array<std::uint8_t, 2>, 4>{{{149, 200}, {201, 200}, {170, 179}, {170, 231}}})
    {
        SCOPED_TRACE(static_cast<int>(x) * 1000 + y);
        world.States().castleSiege.castleSiegeInfo = SwitchHolders();
        Hero().cellX = x;
        Hero().cellY = y;
        text.texts.clear();
        random = CrtRandom(Seed);
        const CrtRandom expected = Advanced(random, HudBaseDraws + 2 * SmallLogicalCloseRandoms);
        ASSERT_TRUE(Hud().HasValue());
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_FALSE(world.States().castleSiege.castleSiegeInfo.has_value());
        EXPECT_TRUE(text.texts.empty());
    }
}

// A panel that draws every window and the panels' dialog by writing down which one it was asked for.
class RecordingWindows final : public Client::Ui::IPanel, public Client::Ui::IPanelDialog
{
public:
    [[nodiscard]] Client::Core::Expected<void, std::string>
    Draw(Client::Ui::PanelId window, GameHudContext& /*context*/, Client::Ui::PanelRegistry& /*panels*/) override
    {
        drawn.push_back(window);
        return {};
    }
    [[nodiscard]] Client::Core::Expected<bool, std::string> Answer(Client::Ui::PanelDialogOwner /*owner*/,
                                                                   std::uint32_t /*reason*/) override
    {
        return false;
    }
    [[nodiscard]] Client::Core::Expected<void, std::string>
    StepTheDialog(const Client::Ui::GameUiContext& /*frame*/) override
    {
        return {};
    }
    [[nodiscard]] Client::Core::Expected<void, std::string> DrawTheDialog(GameHudContext& /*context*/) override
    {
        drawn.push_back(DialogMark);
        return {};
    }

    static constexpr Client::Ui::PanelId DialogMark = 0;
    std::vector<Client::Ui::PanelId> drawn;
};

// 18. 0x5f7440 and 0x6579e0 ask each window's panel in their order, closed or open (each one checks its own), and the
// panels' dialog last.
TEST_F(GameHudTest, TheEighteenthChildAsksTheWindowsInTheirOrderAndTheDialogLast)
{
    using namespace Client::Ui;
    RecordingWindows recorder;
    PanelTable& table = world.PanelTable();
    table.RegisterTheWindows(AllPanels, recorder);
    table.RegisterTheDialog(&recorder);
    const auto drawn = Hud();
    table.Unregister(recorder);
    table.RegisterTheDialog(nullptr);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(recorder.drawn,
              (std::vector<PanelId>{PartyPanel, CharacterPanel, InventoryPanel, TradePanel, PersonalShopPanel,
                                    NpcShopPanel, ChaosBoxPanel, TrainerPanel, SiegeWeaponPanel, WarehousePanel,
                                    EventNpcPanel, QuestPanel, PetPanel, Panel2000, CommandsPanel, SecondGuildPanel,
                                    GuildPanel, CastleSiegePanel, RecordingWindows::DialogMark}));
}

// 18. A window without the panel that draws it stops the drawing, before the windows after it.
TEST_F(GameHudTest, AWindowWithoutItsPanelStopsTheWindows)
{
    using namespace Client::Ui;
    RecordingWindows recorder;
    PanelTable& table = world.PanelTable();
    RecordingWindows gone;
    table.RegisterTheWindows(AllPanels, recorder);
    table.RegisterTheWindows(QuestPanel, gone);
    table.Unregister(gone);
    const auto drawn = Hud();
    table.Unregister(recorder);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_EQ(drawn.Error(), "0x5f7440(0x8): la ventana sin el panel que la dibuja");
    EXPECT_EQ(recorder.drawn, (std::vector<PanelId>{PartyPanel, CharacterPanel, InventoryPanel, TradePanel,
                                                    PersonalShopPanel, NpcShopPanel, ChaosBoxPanel, TrainerPanel,
                                                    SiegeWeaponPanel, WarehousePanel, EventNpcPanel}));
}

// What the batch and the text drawer recorded, in order, and the rand() state, as the bytes of an FNV-1a.
class DrawnBytes
{
public:
    void Add(std::uint64_t value)
    {
        for (int shift = 0; shift < 64; shift += 8)
            m_bytes.push_back(static_cast<std::byte>((value >> shift) & 0xffu));
    }

    void Add(float value)
    {
        Add(std::uint64_t{std::bit_cast<std::uint32_t>(value)});
    }

    void Add(std::string_view text)
    {
        Add(std::uint64_t{text.size()});
        for (const char letter : text)
            Add(std::uint64_t{static_cast<unsigned char>(letter)});
    }

    [[nodiscard]] std::uint64_t Digest() const
    {
        return Client::Tests::Fnv1a64(m_bytes);
    }

private:
    std::vector<std::byte> m_bytes;
};

// Each quad of the batch with its texture, blend and alpha test (the ranges it shares with its neighbors left out),
// each text, and the rand() state.
std::uint64_t DigestOf(const SpriteBatch& sprites, const Client::Tests::RecordingTextDrawer& text,
                       const CrtRandom& random)
{
    DrawnBytes digest;
    const auto vertices = sprites.Vertices();
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        for (std::size_t quad = command.firstVertex; quad < command.firstVertex + command.vertexCount; quad += 6)
        {
            digest.Add(std::uint64_t{command.texture ? command.texture->value : 0x10000u});
            digest.Add(static_cast<std::uint64_t>(command.blend));
            digest.Add(std::uint64_t{command.alphaTest});
            for (std::size_t at = quad; at < quad + 6; ++at)
            {
                const SpriteVertex& vertex = vertices[at];
                for (const float value : {vertex.x, vertex.y, vertex.u, vertex.v, vertex.color.red, vertex.color.green,
                                          vertex.color.blue, vertex.color.alpha})
                    digest.Add(value);
            }
        }
    }
    for (const Client::Tests::RecordedText& line : text.texts)
    {
        digest.Add(static_cast<std::uint64_t>(line.x));
        digest.Add(static_cast<std::uint64_t>(line.y));
        digest.Add(line.text);
        digest.Add(static_cast<std::uint64_t>(line.style.font));
        digest.Add(std::uint64_t{Client::Render::BitsOf(line.style.colors.text)});
        digest.Add(std::uint64_t{Client::Render::BitsOf(line.style.colors.background)});
    }
    digest.Add(std::uint64_t{random.State()});
    return digest.Digest();
}

// 18. 0x5f7440 and 0x6579e0 with every window open at once, even those that close each other: what they draw, in
// their order, and the rand() of their checks.
TEST_F(GameHudTest, TheEighteenthChildDrawsTheWindowsInItsOrder)
{
    Client::Ui::PanelState& panels = world.Panels();
    panels.party = 1;
    panels.character = 1;
    panels.inventory = 1;
    panels.trade = 1;
    panels.personalShop = 1;
    panels.npcShop = 1;
    panels.chaosBox = 1;
    panels.warehouse = 1;
    panels.eventNpc = 1;
    panels.panel2000 = 1;
    panels.delegated.trainer = 1;
    panels.delegated.quest = 1;
    panels.delegated.pet = 2;
    panels.delegated.commands = 1;
    panels.delegated.secondGuild = 1;
    panels.delegated.guild = 1;
    panels.delegated.castleSiege = 1;
    panels.delegated.siegeWeapon = 1;
    panels.delegated.siegeGate = 1;
    panels.field78abb00 = 1;
    panels.delegated.panelDialog.opened = 1;
    panels.delegated.panelDialog.lineCount = 1;
    panels.delegated.panelDialog.lines[0] = "?";
    // The shop draws through its document's port.
    int shops = 0;
    world.States().npcWindows.ports.showShop = [&shops](const Client::Npc::ShopView&)
    {
        ++shops;
        return std::optional<Client::Kernel::ShopLayout>{};
    };
    // So do the warehouse and window 0x2000.
    int vaults = 0;
    int agreements = 0;
    world.States().npcWindows.ports.showVault = [&vaults](const Client::Npc::VaultView&)
    {
        ++vaults;
        return std::optional<Client::Kernel::VaultLayout>{};
    };
    world.States().npcWindows.ports.showAgreement = [&agreements](const Client::Npc::AgreementView&)
    {
        ++agreements;
        return std::optional<Client::Kernel::AgreementLayout>{};
    };
    // And the personal shop.
    int personalShops = 0;
    world.States().personalShopPorts.show = [&personalShops](const Client::Hud::PersonalShopView&)
    {
        ++personalShops;
        return std::optional<Client::Kernel::PersonalShopLayout>{};
    };
    // And the pet trainer's menu.
    int trainers = 0;
    world.States().npcWindows.trainerPorts.showSmall = [&trainers](const Client::PetTrainer::TrainerSmallView&)
    {
        ++trainers;
        return std::optional<Client::Kernel::TrainerLayout>{};
    };
    // And the warehouse keypad, of stage 30.
    world.GameUi().field78abb20 = 1;
    int keypads = 0;
    world.States().keypadPorts.show = [&keypads](const Client::Warehouse::KeypadView&)
    {
        ++keypads;
        return std::optional<Client::Kernel::KeypadLayout>{};
    };
    // And the chaos box.
    int chaosBoxes = 0;
    world.States().chaosMix.ports.show = [&chaosBoxes](const Client::ChaosMix::ChaosBoxView&)
    {
        ++chaosBoxes;
        return std::optional<Client::Kernel::ChaosBoxLayout>{};
    };
    // And the trade.
    int trades = 0;
    world.States().tradePorts.show = [&trades](const Client::Hud::TradeView&)
    {
        ++trades;
        return std::optional<Client::Kernel::TradeLayout>{};
    };
    // And the siege weapon's and the gate's windows.
    KeepTheSiegeViews();
    GameHudContext context = Context();
    context.chosenServer = std::uint16_t{1};
    const auto drawn = Client::Hud::DrawTheHud(context, Client::Session::HudModuleStatesOf(context.world));
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(trades, 1);
    EXPECT_EQ(shops, 1);
    EXPECT_EQ(vaults, 1);
    EXPECT_EQ(agreements, 1);
    EXPECT_EQ(personalShops, 1);
    EXPECT_EQ(keypads, 1);
    EXPECT_EQ(trainers, 1);
    EXPECT_EQ(chaosBoxes, 1);
    // Without the inventory window's 80 quads and 5 texts (632 and 152 before): its documents draw them (inventory Task
    // 4); and without the party window's and the commands' 61 quads (3 and 58, the texts' markers apart) and 20 texts
    // (552 and 147 before): their documents draw them (social Task 3); and without the guild's windows' 13 quads and 9
    // texts (491 and 127 before): their documents draw them (social Task 6). The rand() of their checks are the same.
    // Without the character window's 8 quads and 17 texts (478 and 118 before): its document draws it (character Task
    // 7). The rand() of its checks is the same. Without the pet window's 12 quads and 5 texts (470 and 101 before):
    // its documents draw them (character Task 8). Without the quest window's 5 quads and 2 texts (458 and 96 before):
    // its document draws it (character Task 9). Without the panels' dialog's 2 quads and 1 text (453 and 94 before):
    // its document draws them (dialogs Task 15); at this height of 0 its box is its two edges, and its line "?".
    // Without the NPC shop's 124 quads and 2 texts (451 and 93 before): its document draws it (shop Task 6). Without
    // the warehouse's and window 0x2000's 132 quads and 16 texts (327 and 91 before): their documents draw them (shop
    // Task 7); the quads and texts left are the same. Without what documents draw now (195 and 75 before): the Devil
    // Square window's 8 quads and 13 texts, the chips window's 4 and 9 and the castle registration's 8 and 12 (events
    // Tasks 4, 5 and 9), the trade window's 74 and 13 (shop Task 10) and the personal shop's 35 and 3 (shop Task 11).
    // The other quads and texts, and the rand() of their checks, are the same. Without the pet trainer's menu's 10
    // quads and 5 texts (66 and 25 before), which its port takes (shop Task 14). Without the chaos box's 35 quads and
    // 7 texts (56 and 20 before), which its port takes (shop Task 15). Without the siege weapon's and the gate's
    // windows' 21 quads and 13 texts, which their documents draw (events Task 14): nothing ported is left.
    EXPECT_EQ(siegeShown.weapon, 1);
    EXPECT_TRUE(siegeShown.gate);
    EXPECT_EQ(QuadsOf(sprites).size(), 0u);
    EXPECT_EQ(text.texts.size(), 0u);
    // The rand() state apart, so the digest's re-baseline above cannot hide a change of the reads in it.
    EXPECT_EQ(random.State(), 0xaa1ad89cu);
    EXPECT_EQ(DigestOf(sprites, text, random), 0x640b37bae31e9ab9ull);
}

// A %s without a 0 before the end of the 0x36 bytes would keep reading the heap (Q-C1403): it stops with the address.
TEST_F(GameHudTest, ASwitchHolderTextWithoutItsZeroCuts)
{
    world.States().castleSiege.castleSiegeInfo = SwitchHolders();
    auto& holders = *world.States().castleSiege.castleSiegeInfo;
    for (std::size_t at = 0x1b + 8; at < holders.size(); ++at)
        holders.at(at) = 'z';
    Hero().cellX = 170;
    Hero().cellY = 200;
    const auto drawn = Hud();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("Q-C1403"), std::string::npos) << drawn.Error();
}
// ADR 0031 decision 10: at 75 % the sides lie on the bottom of a 1080p screen, but the status icons keep their row 1
// from the screen's top (GL's y from the bottom), on the left edge.
TEST_F(GameHudTest, At75PercentTheStatusIconsStayOnTheScreensTop)
{
    const Client::Tests::ScopedInterfaceScale scale(75);
    Hero().flags78 = 0x10000;
    sprites.Begin(Client::Core::PixelSize{1920, 1080});
    std::optional<Client::Render::CanvasTransform> on;
    notices.show = [this, &on](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
    {
        if (layer != Client::Hud::HeroNoticeLayer::Icons)
            return;
        on = drawing->canvas;
        shownNotices.insert_or_assign(layer, view);
    };
    {
        const Client::Render::CanvasScope hud(sprites, Client::Render::Canvas::Hud);
        ASSERT_TRUE(HudKeepingTheNoticesPort().HasValue());
    }
    // The document draws on the left edge's canvas from the screen's top: its row 1 is 1.6875 pixels down.
    ASSERT_TRUE(on.has_value());
    EXPECT_EQ(*on, Client::Render::ScreenLayout::For({1920, 1080}).Transform(Client::Render::Canvas::LeftTop));
    ASSERT_EQ(shownNotices.at(Client::Hud::HeroNoticeLayer::Icons).icons.size(), 1U);
    EXPECT_EQ(shownNotices.at(Client::Hud::HeroNoticeLayer::Icons).icons[0].left, 180);
}

// The arrows' column too, on the right edge: the count at row 4.
TEST_F(GameHudTest, At75PercentTheArrowsCountStaysOnTheScreensTop)
{
    const Client::Tests::ScopedInterfaceScale scale(75);
    ItemState& arrows = world.OwnCharacter().equipment[0];
    arrows.id = 0x80f;
    arrows.durability = 100;
    sprites.Begin(Client::Core::PixelSize{1920, 1080});
    std::optional<Client::Render::CanvasTransform> on;
    notices.show = [this, &on](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
    {
        if (layer != Client::Hud::HeroNoticeLayer::Warnings)
            return;
        on = drawing->canvas;
        shownNotices.insert_or_assign(layer, view);
    };
    {
        const Client::Render::CanvasScope hud(sprites, Client::Render::Canvas::Hud);
        ASSERT_TRUE(HudKeepingTheNoticesPort().HasValue());
    }
    ASSERT_TRUE(on.has_value());
    EXPECT_EQ(*on, Client::Render::ScreenLayout::For({1920, 1080}).Transform(Client::Render::Canvas::RightTop));
    ASSERT_EQ(Warnings().ammo.size(), 1U);
    EXPECT_EQ(Warnings().ammo[0].left, 640 - 0x41);
    EXPECT_EQ(Warnings().ammo[0].top, 4);
}

} // namespace
