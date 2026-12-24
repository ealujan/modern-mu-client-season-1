#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Input/Key.h"
#include "Items/HudItems.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Monsters/NpcNames.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Gui/SkinFiles.h"
#include "Scenes/GameScene.h"
#include "Tables/ItemRecord.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/TooltipView.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ItemTooltipScenes.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include "Kernel/ItemState.h"
#include "Ui/Widget.h"
#include <format>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <initializer_list>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The item's, repair's, pets' and sale's tooltips, recorded before they move (tooltips Task 2): each state's drawing,
// what each frame of the presses did, and what the stage gets from the frame.
namespace
{
namespace Ui = Client::Ui;
namespace Tables = Client::Tables;
namespace Items = Client::Items;
namespace Kernel = Client::Kernel;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

constexpr std::string_view QuadsHeader =
    "tooltips Task 2, Step 1: the quads of each state of support/ItemTooltipScenes.h at 1024 x 768 and 1920 x 1080,\n"
    "as DrawTheTooltips drew them with 0x5af090 (no document), with the batch's hand-off after each.";

constexpr std::string_view AfterHeader =
    "tooltips Task 2, Step 1: per item, repair, pet and sale state and size, what the stage left besides its quads\n"
    "(support/TooltipScenes.h, AfterLine): the DC, the flags, the lines' next and halves, the access counts, the\n"
    "rand(), the packets and each drawn text's bytes (hex) in draw order.";

constexpr std::string_view PressesHeader =
    "tooltips Task 2, Step 3: each frame of the presses that hover items (test_item_tooltip_scenes.cpp) at\n"
    "1920 x 1080, recorded before any tooltip moved: the state after the step, the rand() after the draw with the\n"
    "texts it drew, the packets the GameServer got, and TooltipProbe.";

constexpr std::string_view HandOffHeader =
    "tooltips Task 2, Step 2: the batch's hand-off around the stage \"tooltips\" at 1920 x 1080. \"in\" is read from\n"
    "a real frame when the options panel, the stage right before, draws; the open panel holds the game, so no item\n"
    "of that frame is under the mouse. \"out\" is derived, because no later stage of the frame has a seam that shows\n"
    "the batch's colour: the stage run alone, from a batch with the \"in\" state, on a new TooltipScene with a sword\n"
    "in the inventory. It is the \"leaves\" line that every case of items-quads.txt holds, so it adds no check of\n"
    "its own.";

std::vector<TooltipDrawn> Everywhere()
{
    std::vector<TooltipDrawn> drawn;
    for (const TooltipState& state : Client::Tests::ItemTooltipStates())
    {
        SCOPED_TRACE(state.name);
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Client::Tests::DrawnTooltip(state, screen));
    }
    return drawn;
}

TEST(ItemTooltipStatesTest, TheRecordedItemTooltipsAreTodays)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const TooltipDrawn& one : Everywhere())
    {
        quads.push_back(one.quads);
        after.push_back(one.after);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("items-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("items-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states draw or leave something different unless one says it repeats the other.
TEST(ItemTooltipStatesTest, NoTwoStatesAreTwins)
{
    const auto states = Client::Tests::ItemTooltipStates();
    const std::vector<TooltipDrawn> drawn = Everywhere();
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    const auto looksAlike = [&drawn](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < sizes; ++size)
        {
            const TooltipDrawn& a = drawn[one * sizes + size];
            const TooltipDrawn& b = drawn[other * sizes + size];
            if (a.quads.vertices != b.quads.vertices)
                return false;
        }
        return true;
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            // The three that draw no box draw the same nothing.
            const bool nothing = drawn[one * sizes].quads.vertices.empty();
            if (nothing)
                continue;
            EXPECT_EQ(looksAlike(one, other), states[other].sameAs == states[one].name)
                << states[one].name << " and " << states[other].name;
        }
    }
}

// Every state draws a box, but the ones named for drawing none; and the states' lines use the eleven kinds.
TEST(ItemTooltipStatesTest, TheStatesCoverTheKinds)
{
    const std::set<std::string_view> drawNothing{"reparar-sin-arreglo", "caballo-primera-vez", "aviso-de-venta-fuera"};
    std::set<std::int32_t> kinds;
    for (const TooltipState& state : Client::Tests::ItemTooltipStates())
    {
        SCOPED_TRACE(state.name);
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        state.draw(scene);
        EXPECT_EQ(scene.sprites.Vertices().empty(), drawNothing.contains(state.name));
        if (scene.sprites.Vertices().empty())
            continue;
        const Client::Tooltips::TooltipLines& lines = scene.world.Hud().tooltip;
        for (std::size_t i = 0; i < Client::Tooltips::TooltipLineCount && !lines.text[i].empty(); ++i)
        {
            if (lines.text[i] != "\n" && lines.text[i] != " ")
                kinds.insert(lines.colors[i]);
        }
    }
    EXPECT_EQ(kinds, (std::set<std::int32_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
}

// ------------------------------------------------------------------------------------------------------------------
// The view (tooltips Task 3)

// A port that keeps each view and takes it, so that nothing is drawn.
struct KeptViews
{
    std::vector<Ui::TooltipView> views;
    Ui::TooltipPorts ports{.show = [this](const Ui::TooltipView& view, const Client::Render::CanvasTransform&)
                           {
                               views.push_back(view);
                               return true;
                           }};
};

const TooltipState& StateNamed(std::string_view name)
{
    const auto states = Client::Tests::ItemTooltipStates();
    const auto found = std::ranges::find_if(states, [name](const TooltipState& state) { return state.name == name; });
    EXPECT_NE(found, states.end()) << name;
    return found != states.end() ? *found : states.front();
}

// The drawn lines of HudState::tooltip as a view holds them: up to the first empty one, without the gaps.
std::vector<std::string> LinesOf(const Client::Tooltips::TooltipLines& lines)
{
    std::vector<std::string> drawn;
    for (std::size_t i = 0; i < Client::Tooltips::TooltipLineCount && !lines.text[i].empty(); ++i)
    {
        if (lines.text[i] != "\n" && lines.text[i] != " ")
            drawn.push_back(std::format("{}|{}|{}", Client::Core::DecodeWindows1252(lines.text[i]), lines.colors[i],
                                        lines.bold[i] != 0));
    }
    return drawn;
}

std::vector<std::string> LinesOf(const Ui::TooltipView& view)
{
    std::vector<std::string> drawn;
    for (const Ui::TooltipLineView& line : view.lines)
        drawn.push_back(std::format("{}|{}|{}", line.text, static_cast<int>(line.kind), line.bold));
    return drawn;
}

TEST(ItemTooltipViewTest, TheItemViewHoldsItsLines)
{
    constexpr std::array<std::pair<std::string_view, Ui::TooltipSource>, 6> States{
        {{"arma-mas-9", Ui::TooltipSource::Item},
         {"otra-clase", Ui::TooltipSource::Item},
         {"propia-un-millon", Ui::TooltipSource::Item},
         {"reparar-danada", Ui::TooltipSource::Repair},
         {"caballo", Ui::TooltipSource::Pet},
         {"cuervo", Ui::TooltipSource::Pet}}};
    for (const auto& [name, source] : States)
    {
        SCOPED_TRACE(name);
        const TooltipState& state = StateNamed(name);
        KeptViews kept;
        const TooltipDrawn drawn =
            Client::Tests::DrawnTooltip(state, {1024, 768},
                                        [&](Client::Tests::TooltipScene& scene)
                                        {
                                            scene.context.tooltips = &kept.ports;
                                            state.draw(scene);
                                            ASSERT_EQ(kept.views.size(), 1u);
                                            EXPECT_EQ(kept.views.front().source, source);
                                            EXPECT_FALSE(LinesOf(kept.views.front()).empty());
                                            EXPECT_EQ(LinesOf(kept.views.front()), LinesOf(scene.world.Hud().tooltip));
                                        });
        EXPECT_EQ(kept.views.size(), 1u);
        EXPECT_TRUE(drawn.quads.vertices.empty());
    }
}

// The one view of `state`, with the anchor the hover wrote.
Ui::TooltipView ViewOf(const TooltipState& state, Ui::Point& hovered)
{
    KeptViews kept;
    static_cast<void>(Client::Tests::DrawnTooltip(state, {1024, 768},
                                                  [&](Client::Tests::TooltipScene& scene)
                                                  {
                                                      hovered = {scene.world.GameUi().skillTooltipX,
                                                                 scene.world.GameUi().skillTooltipY};
                                                      scene.context.tooltips = &kept.ports;
                                                      state.draw(scene);
                                                  }));
    EXPECT_EQ(kept.views.size(), 1u) << state.name;
    return kept.views.empty() ? Ui::TooltipView{} : kept.views.front();
}

TEST(ItemTooltipViewTest, TheAnchorIsTheItemsRectangle)
{
    // A 2 × 3 armor in the top row of the NPC's grid, with no room above it.
    const TooltipState armor = Client::Tests::ItemState(
        "armadura-arriba",
        [](Client::Tests::TooltipScene& scene)
        {
            const Kernel::ItemState item = Client::Tests::ItemOf(scene, {.type = Client::Tests::LeatherArmor});
            const auto record = Tables::ItemRecordAt(Client::Tests::ItemTooltipData().items->table, item.id);
            ASSERT_TRUE(record.has_value());
            ASSERT_EQ(record->Width(), 2);
            ASSERT_EQ(record->Height(), 3);
            Client::Tests::PutInCell(scene.world.NpcGrids().grid, 2, 0, item);
            Client::Tests::Hover(scene, Ui::HoveredItem::Place::NpcGridCell, 2, 0, 275, 50, item);
        });
    Ui::Point hovered{};
    const Ui::TooltipView item = ViewOf(armor, hovered);
    EXPECT_EQ(item.anchor, (Ui::TooltipAnchor{.x = hovered.x, .top = hovered.y, .bottom = hovered.y + 60}));
    EXPECT_EQ(item.top, item.anchor.bottom);
    const Ui::TooltipView repair = ViewOf(StateNamed("reparar-danada"), hovered);
    const auto sword = Tables::ItemRecordAt(Client::Tests::ItemTooltipData().items->table, Client::Tests::ShortSword);
    ASSERT_TRUE(sword.has_value());
    EXPECT_EQ(repair.anchor,
              (Ui::TooltipAnchor{.x = hovered.x, .top = hovered.y, .bottom = hovered.y + sword->Height() * 20}));
    // The pets' box never goes below: with no room above it starts at the anchor.
    const Ui::TooltipView pet = ViewOf(StateNamed("cuervo-sin-lugar-arriba"), hovered);
    EXPECT_EQ(pet.anchor, (Ui::TooltipAnchor{.x = hovered.x, .top = hovered.y, .bottom = hovered.y}));
    EXPECT_EQ(pet.top, pet.anchor.top);
}

TEST(ItemTooltipViewTest, TheFirstHoverOfAHorseShowsNothing)
{
    const TooltipState& state = StateNamed("caballo-primera-vez");
    KeptViews kept;
    static_cast<void>(Client::Tests::DrawnTooltip(state, {1024, 768},
                                                  [&](Client::Tests::TooltipScene& scene)
                                                  {
                                                      scene.context.tooltips = &kept.ports;
                                                      state.draw(scene);
                                                      EXPECT_EQ(scene.packets.size(), 1u);
                                                  }));
    EXPECT_TRUE(kept.views.empty());
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr float NpcCorner = 260.0f;

std::byte B(std::uint32_t value)
{
    return static_cast<std::byte>(value & 0xffu);
}

// An item's seven bytes: the type's low byte, B1, the durability, B3 with the type's bit 8, B4 and the type's bits 9
// and up.
std::vector<std::byte> ItemBytes(std::uint16_t type, std::int32_t level, std::uint8_t durability,
                                 std::uint8_t excellent = 0)
{
    // B1's skill bit for the horse: its skill's option comes before the 0x96 (Q-C1044 without it).
    constexpr std::uint32_t SkillBit = 0x80;
    return {B(type),
            B((static_cast<std::uint32_t>(level) << 3U) | (type == Client::Tests::DarkHorse ? SkillBit : 0U)),
            B(durability),
            B(static_cast<std::uint32_t>(excellent) | ((type & 0x100U) >> 1U)),
            B(0),
            B((static_cast<std::uint32_t>(type) >> 9U) << 4U),
            B(0)};
}

struct Listed
{
    std::uint8_t slot = 0;
    std::vector<std::byte> item;
};

// A C2 of `head` (after the two size bytes) with a count and each entry's place and item.
std::vector<std::byte> ListPacket(std::initializer_list<std::uint8_t> head, const std::vector<Listed>& entries)
{
    std::vector<std::byte> packet{B(0xc2), B(0), B(0)};
    for (const std::uint8_t value : head)
        packet.push_back(B(value));
    packet.push_back(B(static_cast<std::uint32_t>(entries.size())));
    for (const Listed& entry : entries)
    {
        packet.push_back(B(entry.slot));
        packet.insert(packet.end(), entry.item.begin(), entry.item.end());
    }
    packet[1] = B(static_cast<std::uint32_t>(packet.size() >> 8U));
    packet[2] = B(static_cast<std::uint32_t>(packet.size()));
    return packet;
}

constexpr std::uint16_t Horse = Client::Tests::DarkHorse;
constexpr std::uint16_t Sword = Client::Tests::ShortSword;

ScenePress Hover(Canvas canvas, float x, float y, std::string note)
{
    return {Gesture::Hover, canvas, {x, y}, {}, std::move(note)};
}

ScenePress Click(Canvas canvas, float x, float y, std::string note)
{
    return {Gesture::Left, canvas, {x, y}, {}, std::move(note)};
}

// The middle of cell (column, row) of the grid whose first cell is at (left, top).
ScenePress Over(float left, float top, int column, int row, std::string note)
{
    return Hover(Canvas::Right, left + 20.0f * static_cast<float>(column) + 10.0f,
                 top + 20.0f * static_cast<float>(row) + 10.0f, std::move(note));
}

ScenePress Away()
{
    return Hover(Canvas::Right, 100.0f, 100.0f, "away");
}

// The GUI's texts are read back from its textures, where a centred line that crosses a texture comes in two pieces: a
// played line may have a "|" that the recorded one has not, and differs in nothing else.
bool OnlyCutMore(std::string_view played, std::string_view recorded)
{
    std::size_t at = 0;
    for (const char letter : played)
    {
        if (at < recorded.size() && letter == recorded[at])
            ++at;
        else if (letter != '|')
            return false;
    }
    return at == recorded.size();
}

// `played` with each line that only cuts more than the recording's put as recorded.
std::vector<std::string> Uncut(std::vector<std::string> played, const std::filesystem::path& recording)
{
    if (Client::Tests::RecordingGuiData())
        return played;
    std::ifstream file(recording, std::ios::binary);
    std::size_t next = 0;
    for (std::string line; next < played.size() && std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (line.starts_with('#'))
            continue;
        if (OnlyCutMore(played[next], line))
            played[next] = line;
        ++next;
    }
    return played;
}

// The game scene with the hero's items as a F3 10 leaves them: a sword (grid 0), a damaged one (2), two horses (4
// and 6), a jewel (27) and a sword under it (43); an armor worn, damaged; and a sword in the personal
// shop's grid.
class ItemTooltipScenesTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        own.level = 150;
        own.strength = 300;
        own.agility = 200;
        own.zen = 12345678;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        TheInventoryReply();
        m_world->States().tables.npcNames = Client::Monsters::NpcNameTableOf(m_data->npcNames);
    }

    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &m_data->itemSets->options,
                                              .itemSetTables = &*m_data->itemSets};
    }

    void TheInventoryReply()
    {
        Receive(ListPacket({0xf3, 0x10}, {{3, ItemBytes(Client::Tests::LeatherArmor, 0, 5)},
                                          {12 + 6, ItemBytes(Horse, 0, 255)},
                                          {12, ItemBytes(Sword, 0, 22)},
                                          {12 + 2, ItemBytes(Sword, 3, 5)},
                                          {12 + 4, ItemBytes(Horse, 0, 255)},
                                          {12 + 27, ItemBytes(Client::Tests::Bless, 0, 1)},
                                          {12 + 43, ItemBytes(Sword, 9, 20, 0x21)},
                                          {76 + 9, ItemBytes(Sword, 1, 20)}}),
                true);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }

    void Server(std::vector<std::byte> packet, bool encrypted)
    {
        Receive(std::move(packet), encrypted);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }

    // The NPC's window `result` of the 30, and its 31's list.
    void Npc(std::uint8_t result, std::uint8_t grid, const std::vector<Listed>& entries)
    {
        Server({B(0xc1), B(4), B(0x30), B(result)}, true);
        Run("opened");
        Server(ListPacket({0x31, grid}, entries), false);
        Run("listed");
    }

    std::vector<std::string> Stretch(const std::vector<ScenePress>& presses)
    {
        std::vector<std::string> lines = PlayTheScript(presses, Client::Tests::TooltipProbe);
        m_played.insert(m_played.end(), lines.begin(), lines.end());
        return lines;
    }

    [[nodiscard]] std::string Name(std::uint16_t type) const
    {
        const auto record = Tables::ItemRecordAt(m_data->items->table, type);
        return record ? Items::ItemRecordName(*record) : std::string("?");
    }

    // The frame of the second line of the hover `note` showed a box with `text` for the item at place `place`.
    void ExpectShows(const std::vector<std::string>& lines, std::string_view note, int place,
                     std::string_view text) const
    {
        const std::string line = LineOf(lines, note);
        EXPECT_NE(line.find(std::string(text)), std::string::npos) << line;
        EXPECT_NE(line.find(" hover=" + std::to_string(place) + ":"), std::string::npos) << line;
    }

    [[nodiscard]] static std::string LineOf(const std::vector<std::string>& lines, std::string_view note)
    {
        const std::string label = std::string(note) + " hover ";
        for (std::string line : lines)
        {
            if (!line.starts_with(label))
                continue;
            // Without the separators, which may cut a name (OnlyCutMore).
            std::erase(line, '|');
            return line;
        }
        ADD_FAILURE() << "no frame " << label;
        return {};
    }

    static void ExpectGone(const std::vector<std::string>& lines, std::string_view text)
    {
        EXPECT_EQ(LineOf(lines, "away").find(std::string(text)), std::string::npos) << LineOf(lines, "away");
    }

    void TheInventoryAndTheEquipment();
    void TheRepair();
    void TheHorse();
    void TheNpcShop();
    void TheNpcBoxes();
    void TheTrade();
    void ThePersonalShops();
    void TheSaleWarning();

    void CloseTheWindows()
    {
        m_world->Cursor() = Kernel::CursorItem{};
        m_world->Panels() = Ui::PanelState{};
        m_world->GameUi().hoveredItem = Ui::HoveredItem{};
        m_world->GameUi().field78abb39 = 0;
        m_world->GameUi().field5767954 = 0;
        m_world->Trade().warningKind = 0;
        m_world->DialogBox() = {};
        m_world->Dialogs() = {};
        TheInventoryReply();
        m_world->Panels().inventory = 1;
        Run("fresh");
    }

    std::vector<std::string> m_played;
};

constexpr float GridLeft = 465.0f;
constexpr float GridTop = 200.0f;
constexpr int InventoryPlace = static_cast<int>(Ui::HoveredItem::Place::InventoryCell);
constexpr int EquipmentPlace = static_cast<int>(Ui::HoveredItem::Place::Equipment);

void ItemTooltipScenesTest::TheInventoryAndTheEquipment()
{
    const auto lines = Stretch({{Gesture::Key, Canvas::Right, {100.0f, 100.0f}, Client::Input::Key::I, "open-with-i"},
                                Over(GridLeft, GridTop, 0, 0, "inventory-sword"),
                                Away(),
                                Hover(Canvas::Right, 545.0f, 120.0f, "worn-armor"),
                                Away()});
    ExpectShows(lines, "inventory-sword", InventoryPlace, Name(Sword));
    ExpectShows(lines, "worn-armor", EquipmentPlace, Name(Client::Tests::LeatherArmor));
    ExpectGone(lines, Name(Sword));
    // A click on the cell under the tooltip of the sword below picks that cell's item.
    const auto under =
        Stretch({Over(GridLeft, GridTop, 3, 5, "over-the-lower-sword"),
                 Click(Canvas::Right, GridLeft + 70.0f, GridTop + 70.0f, "click-under-its-tooltip"), Away()});
    ExpectShows(under, "over-the-lower-sword", InventoryPlace, Name(Sword));
    EXPECT_EQ(m_world->Cursor().count, 1);
    EXPECT_EQ(m_world->Cursor().item.id, Client::Tests::Bless);
}

void ItemTooltipScenesTest::TheRepair()
{
    const auto lines =
        Stretch({Click(Canvas::Right, 510.0f, 407.0f, "repair-on"), Over(GridLeft, GridTop, 2, 0, "damaged"), Away(),
                 Hover(Canvas::Right, 545.0f, 120.0f, "worn"), Away()});
    ExpectShows(lines, "damaged", InventoryPlace, "repair=2");
    ExpectShows(lines, "worn", EquipmentPlace, "repair=2");
    const std::string whole = LineOf(Stretch({Over(GridLeft, GridTop, 0, 0, "whole")}), "whole");
    EXPECT_NE(whole.find("repair=1"), std::string::npos) << whole;
    Stretch({Click(Canvas::Right, 510.0f, 407.0f, "repair-off")});
    EXPECT_EQ(m_world->Panels().repairMode, 0);
}

void ItemTooltipScenesTest::TheHorse()
{
    const ScenePress horse = Over(GridLeft, GridTop, 4, 0, "horse");
    const auto first = Stretch({horse});
    EXPECT_NE(first.front().find("sent c10"), std::string::npos) << first.front();
    EXPECT_EQ(first.front().find(Name(Horse)), std::string::npos) << first.front();
    // The A9 of the grid's horse: the pet, the kind, its place, the level and the experience.
    Server({B(0xc1), B(12), B(0xa9), B(1), B(0), B(4), B(10), B(0), B(0xd2), B(4), B(0), B(0)}, false);
    const auto second = Stretch({Over(GridLeft, GridTop, 4, 0, "horse-answered"), Away()});
    ExpectShows(second, "horse-answered", InventoryPlace, "Exp : 1234/");
    EXPECT_NE(LineOf(second, "horse-answered").find("sent -"), std::string::npos);
    // Another place asks again.
    const auto other = Stretch({Over(GridLeft, GridTop, 6, 0, "the-other-horse"), Away()});
    EXPECT_NE(other.front().find("sent c10"), std::string::npos) << other.front();
}

void ItemTooltipScenesTest::TheNpcShop()
{
    CloseTheWindows();
    Npc(0, 0, {{2, ItemBytes(Sword, 0, 20)}});
    const auto lines = Stretch({Over(NpcCorner + 15.0f, 50.0f, 2, 0, "shop-item"), Away(),
                                Over(GridLeft, GridTop, 0, 0, "selling-price"), Away()});
    ExpectShows(lines, "shop-item", static_cast<int>(Ui::HoveredItem::Place::NpcGridCell), Name(Sword));
    ExpectShows(lines, "selling-price", InventoryPlace, Name(Sword));
}

void ItemTooltipScenesTest::TheNpcBoxes()
{
    CloseTheWindows();
    Npc(2, 0, {{2, ItemBytes(Sword, 2, 20)}});
    ExpectShows(Stretch({Over(NpcCorner + 15.0f, 50.0f, 2, 0, "vault-item"), Away()}), "vault-item",
                static_cast<int>(Ui::HoveredItem::Place::NpcGridCell), Name(Sword));
    CloseTheWindows();
    Npc(3, 3, {{2, ItemBytes(Sword, 4, 20)}});
    // The box opens with the dialog that asks which mix (0x8e): its first button.
    Stretch({Click(Canvas::Hud, 320.0f, 197.0f, "regular-mix")});
    ExpectShows(Stretch({Over(NpcCorner + 15.0f, 110.0f, 2, 0, "chaos-item"), Away()}), "chaos-item",
                static_cast<int>(Ui::HoveredItem::Place::ChaosBoxCell), Name(Sword));
    CloseTheWindows();
    Npc(7, 5, {{2, ItemBytes(Sword, 5, 20)}});
    // The trainer's menu, its second button: the box.
    Stretch({Click(Canvas::Right, 320.0f, 221.0f, "trainer-box-button")});
    EXPECT_EQ(m_world->Panels().delegated.trainer, 3);
    Server(ListPacket({0x31, 5}, {{2, ItemBytes(Sword, 5, 20)}}), false);
    ExpectShows(Stretch({Over(275.0f, 110.0f, 2, 0, "trainer-item"), Away()}), "trainer-item",
                static_cast<int>(Ui::HoveredItem::Place::TrainerBoxCell), Name(Sword));
}

void ItemTooltipScenesTest::TheTrade()
{
    CloseTheWindows();
    std::vector<std::byte> accepted(0x14);
    accepted[0] = B(0xc1);
    accepted[1] = B(0x14);
    accepted[2] = B(0x37);
    accepted[3] = B(1);
    accepted[4] = B('O');
    accepted[0xe] = B(20);
    Server(accepted, false);
    Run("trading");
    std::vector<std::byte> added{B(0xc1), B(0x0b), B(0x39), B(2)};
    const std::vector<std::byte> other = ItemBytes(Sword, 6, 20);
    added.insert(added.end(), other.begin(), other.end());
    Server(added, false);
    ExpectShows(Stretch({Over(NpcCorner + 15.0f, 70.0f, 2, 0, "others-trade-item"), Away()}), "others-trade-item",
                static_cast<int>(Ui::HoveredItem::Place::OtherTradeCell), Name(Sword));
    // The own side: the 24 that accepts an item on the own grid (the drop itself needs the published hero).
    std::vector<std::byte> moved{B(0xc1), B(0x0c), B(0x24), B(1), B(0)};
    const std::vector<std::byte> mine = ItemBytes(Sword, 0, 20);
    moved.insert(moved.end(), mine.begin(), mine.end());
    Server(moved, true);
    ExpectShows(Stretch({Away(), Over(NpcCorner + 15.0f, 270.0f, 0, 0, "own-trade-item"), Away()}), "own-trade-item",
                static_cast<int>(Ui::HoveredItem::Place::OwnTradeCell), Name(Sword));
}

void ItemTooltipScenesTest::ThePersonalShops()
{
    CloseTheWindows();
    const auto own = Stretch({{Gesture::Key, Canvas::Right, {100.0f, 100.0f}, Client::Input::Key::S, "open-with-s"},
                              Over(NpcCorner + 15.0f, 110.0f, 1, 1, "own-shop-item"),
                              Away()});
    ExpectShows(own, "own-shop-item", static_cast<int>(Ui::HoveredItem::Place::ShopCell), Name(Sword));
    CloseTheWindows();
    std::vector<std::byte> list(0x37 + 0xc);
    list[0] = B(0xc2);
    list[2] = B(static_cast<std::uint32_t>(list.size()));
    list[3] = B(0x3f);
    list[4] = B(5);
    list[5] = B(1);
    list[7] = B(7);
    list[0x12] = B('T');
    list[0x36] = B(1);
    list[0x37] = B(76 + 9);
    const std::vector<std::byte> sold = ItemBytes(Sword, 7, 20);
    std::ranges::copy(sold, list.begin() + 0x38);
    list[0x37 + 8] = B(0x40);
    list[0x37 + 9] = B(0x42);
    list[0x37 + 10] = B(0x0f);
    Server(list, false);
    const auto other = Stretch({Over(NpcCorner + 15.0f, 110.0f, 1, 1, "others-shop-item"), Away()});
    ExpectShows(other, "others-shop-item", static_cast<int>(Ui::HoveredItem::Place::ShopCell), Name(Sword));
}

// The valuable sword dropped on the shop: the dialog 0x98, and the mouse a unit inside and outside each edge of the
// dialog's item. On the Hud canvas a whole unit x is given as x + .5 (the inventory's TheEdges).
void ItemTooltipScenesTest::TheSaleWarning()
{
    CloseTheWindows();
    Npc(0, 0, {{2, ItemBytes(Sword, 0, 20)}});
    Stretch({Click(Canvas::Right, GridLeft + 70.0f, GridTop + 110.0f, "pick-the-excellent"),
             Click(Canvas::Right, NpcCorner + 125.0f, 250.0f, "drop-on-the-shop")});
    ASSERT_EQ(m_world->Trade().warningKind, 1);
    struct Edge
    {
        float x;
        float y;
        bool inside;
        const char* note;
    };
    constexpr std::array<Edge, 8> Edges{{{245.5f, 145.0f, true, "left-in"},
                                         {244.5f, 145.0f, false, "left-out"},
                                         {284.5f, 145.0f, true, "right-in"},
                                         {285.5f, 145.0f, false, "right-out"},
                                         {265.0f, 115.5f, true, "top-in"},
                                         {265.0f, 114.5f, false, "top-out"},
                                         {265.0f, 174.5f, true, "bottom-in"},
                                         {265.0f, 175.5f, false, "bottom-out"}}};
    for (const Edge& edge : Edges)
    {
        SCOPED_TRACE(edge.note);
        const std::string line = LineOf(Stretch({Hover(Canvas::Hud, edge.x, edge.y, edge.note)}), edge.note);
        EXPECT_EQ(line.find(Name(Sword)) != std::string::npos, edge.inside) << line;
    }
}

TEST_F(ItemTooltipScenesTest, ThePressesDoWhatTheyDid)
{
    TheInventoryAndTheEquipment();
    CloseTheWindows();
    TheRepair();
    CloseTheWindows();
    TheHorse();
    TheNpcShop();
    TheNpcBoxes();
    TheTrade();
    ThePersonalShops();
    TheSaleWarning();
    const std::filesystem::path recording = DataOf("items-presses.txt");
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(recording, Uncut(m_played, recording), PressesHeader))
        ADD_FAILURE() << differ;
}

// The scene opens the item's document at Enter: the hovered item's box of a real frame is the document's, because the
// HUD's context gets the tooltips' port.
TEST_F(ItemTooltipScenesTest, TheHoveredItemsBoxIsTheDocuments)
{
    m_world->Panels().inventory = 1;
    MoveTo(GridLeft + 10.0f, GridTop + 10.0f, Canvas::Right);
    Run("hovered");
    const std::size_t before = m_target.Texts().size();
    m_guiPoints.clear();
    Run("drawn");
    ASSERT_TRUE(m_world->GameUi().hoveredItem.place == Ui::HoveredItem::Place::InventoryCell);
    std::string batch;
    for (std::size_t i = before; i < m_target.Texts().size(); ++i)
        batch += std::string(m_target.Texts()[i].text) + "|";
    const std::string name = m_world->Hud().tooltip.text[1];
    ASSERT_FALSE(name.empty());
    EXPECT_EQ(batch.find(name), std::string::npos) << batch;
    EXPECT_TRUE(std::ranges::any_of(m_guiPoints, [&name](const GuiPoint& point)
                                    { return std::ranges::count(point.texts, name) == 1; }))
        << name;
}

// The document leaves the batch as 0x5af090 did: in a real frame the messages' notice, drawn after the tooltips,
// starts as after the ported box.
TEST_F(ItemTooltipScenesTest, TheNextPortedPieceGetsTheSameState)
{
    constexpr std::string_view Notice = "Aviso del servidor";
    constexpr std::size_t TextAt = 13;
    std::vector<std::byte> packet(TextAt + Notice.size() + 1);
    packet[0] = B(0xc1);
    packet[1] = B(static_cast<std::uint32_t>(packet.size()));
    packet[2] = B(0x0d);
    std::ranges::transform(Notice, packet.begin() + TextAt, [](char letter) { return static_cast<std::byte>(letter); });
    Server(packet, false);
    m_world->Panels().inventory = 1;
    MoveTo(GridLeft + 10.0f, GridTop + 10.0f, Canvas::Right);
    Run("hovered");
    const auto shows = [](std::string_view text)
    { return [text](const GuiPoint& point) { return std::ranges::count(point.texts, text) == 1; }; };
    const auto handOffAtTheNotice = [&]() -> std::optional<Client::Tests::BatchHandOff>
    {
        m_guiPoints.clear();
        Run("drawn");
        const auto found = std::ranges::find_if(m_guiPoints, shows(Notice));
        if (found == m_guiPoints.end())
            return std::nullopt;
        return found->handOff;
    };
    const auto documents = handOffAtTheNotice();
    const std::string name = m_world->Hud().tooltip.text[1];
    ASSERT_TRUE(std::ranges::any_of(m_guiPoints, shows(name))) << name;
    // With no document open, the ported box.
    const auto closed = m_scene->OpenTheTooltips({});
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    const auto ported = handOffAtTheNotice();
    ASSERT_FALSE(std::ranges::any_of(m_guiPoints, shows(name))) << name;
    ASSERT_TRUE(documents.has_value() && ported.has_value());
    EXPECT_EQ(*documents, *ported);
}

// The stage "tooltips" with the document, from the recorded "in", ends in the recorded "out".
TEST(ItemTooltipDocumentTest, TheStageLeavesTheRecordedBatch)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("items-handoff.txt"));
    const auto in = std::ranges::find(recorded, std::string("in"), &RecordedCase::name);
    const auto out = std::ranges::find(recorded, std::string("out"), &RecordedCase::name);
    ASSERT_TRUE(in != recorded.end() && out != recorded.end());
    Client::Tests::TooltipHost host({1920, 1080});
    Client::Tests::TooltipScene scene({1920, 1080});
    scene.sprites.SetColor(in->handOff.color);
    scene.sprites.SetBlend(in->handOff.blend);
    if (!in->handOff.alphaTest)
        scene.sprites.SetBlendWithoutAlphaTest();
    Client::Tests::TheTooltipHero(scene);
    Client::Tests::InInventory(scene, {.type = Sword}, 0, 0);
    scene.context.tooltips = &host.ports;
    Client::Tests::DrawTheStage(scene);
    EXPECT_FALSE(host.drawn.empty());
    EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), out->handOff);
}

// Every recorded state's box, drawn by the documents, vertex by vertex.
TEST(ItemTooltipDocumentTest, TheDocumentDrawsTheRecordedItemTooltips)
{
    const std::vector<RecordedCase> ported = Client::Tests::ReadRecordedCases(DataOf("items-quads.txt"));
    for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
    {
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const TooltipState& state : Client::Tests::ItemTooltipStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const auto recorded = std::ranges::find_if(ported, [&](const RecordedCase& one)
                                                       { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(recorded, ported.end());
            Client::Tests::ExpectTheSameVertices(Client::Tests::DrawnByTheDocuments(host, state, screen, state.draw),
                                                 recorded->vertices);
        }
    }
}

// Where the hovered sword's box starts in a scene of `skin`: the first vertex the GUI draws of it, and its anchor.
class HoveredBox : public ItemTooltipScenesTest
{
public:
    struct Place
    {
        float x = 0.0f, y = 0.0f;
        Ui::Point anchor{};
    };

    HoveredBox(std::string skin, float gridTop) : m_skin(std::move(skin)), m_gridTop(gridTop) {}

    void TestBody() override {}

    Place Measure()
    {
        SetUp();
        m_world->Panels().inventory = 1;
        MoveTo(GridLeft + 10.0f, m_gridTop + 10.0f, Canvas::Right);
        Run("hovered");
        m_guiPoints.clear();
        Run("drawn");
        const std::string name = m_world->Hud().tooltip.text[1];
        Place place{.anchor = {m_world->GameUi().skillTooltipX, m_world->GameUi().skillTooltipY}};
        const auto box = std::ranges::find_if(m_guiPoints, [&name](const GuiPoint& point)
                                              { return std::ranges::count(point.texts, name) == 1; });
        EXPECT_NE(box, m_guiPoints.end()) << m_skin << ": " << name;
        if (box != m_guiPoints.end())
        {
            place.x = box->firstX;
            place.y = box->firstY;
        }
        TearDown();
        return place;
    }

protected:
    std::string SkinName() const override
    {
        return m_skin;
    }

private:
    std::string m_skin;
    float m_gridTop = 0.0f;
};

// The skin `movida` has the grid 10 units lower, and its ayuda-objeto the box 30 units to the right: the same cell's
// tooltip hangs 10 lower, and is drawn there and 30 to the right.
TEST(ItemTooltipDocumentTest, AMovedGridMovesItsTooltip)
{
    const HoveredBox::Place plain = HoveredBox(std::string(Client::Gui::Season1Skin), GridTop).Measure();
    const HoveredBox::Place moved = HoveredBox("movida", GridTop + 10.0f).Measure();
    EXPECT_EQ(moved.anchor.x, plain.anchor.x);
    EXPECT_EQ(moved.anchor.y, plain.anchor.y + 10);
    const Client::Render::CanvasTransform right =
        Client::Render::ScreenLayout::For({1920, 1080}).Transform(Canvas::Right);
    EXPECT_NEAR(moved.x - plain.x, right.Width(30.0f), 1.0f);
    // The recorded y grows upwards.
    EXPECT_NEAR(plain.y - moved.y, right.Height(10.0f), 1.0f);
}

// The batch when the stage "tooltips" starts and when it ends.
TEST_F(ItemTooltipScenesTest, TheTooltipsStartAndEndAsInARealFrame)
{
    m_world->Panels().inventory = 1;
    m_world->GameUi().optionsRequested = true;
    Run("opened");
    ASSERT_TRUE(DocumentOpen("opciones"));
    m_guiPoints.clear();
    Run("drawn");
    const auto options = std::ranges::find_if(m_guiPoints.rbegin(), m_guiPoints.rend(),
                                              [](const GuiPoint& point) { return point.drew; });
    ASSERT_NE(options, m_guiPoints.rend());
    const Client::Tests::BatchHandOff in = options->handOff;

    Client::Tests::TooltipScene scene(Screen());
    scene.sprites.SetColor(in.color);
    scene.sprites.SetBlend(in.blend);
    if (!in.alphaTest)
        scene.sprites.SetBlendWithoutAlphaTest();
    const Client::Tests::ItemSpec sword{.type = Sword};
    Client::Tests::TheTooltipHero(scene);
    Client::Tests::InInventory(scene, sword, 0, 0);
    Client::Tests::DrawTheStage(scene);
    const std::vector<RecordedCase> handOffs{
        {.name = "in", .screen = Screen(), .handOff = in},
        {.name = "out", .screen = Screen(), .handOff = Client::Tests::HandOffOf(scene.sprites)}};
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("items-handoff.txt"), handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
}
} // namespace
