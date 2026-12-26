#include "Core/Windows1252BestFit.h"
#include "CastleSiege/CastleWindowView.h"
#include "support/CastleScenes.h"

#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Ui/BoxedText.h"
#include "Ui/HelpView.h"
#include "Ui/Widget.h"
#include "Ui/OldWindowBase.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Guild/GuildState.h"
#include "Audio/SoundId.h"
#include "CastleSiege/CastleSeniorWindow.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Scenes/GameScene.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/OldControls.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/WindowZones.h"
#include "support/DialogScenes.h"
#include "support/EventMaps.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/GuildScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <functional>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint32_t Seed = 0x5eed0ca5u;
constexpr std::uint8_t MasterPost = MasterStatus;
// The talk's kind (0x30) that opens the Castle Senior's window.
constexpr std::uint8_t TalkCastleSenior = 12;
// The Rena (14/21) at level 3: a mark of the siege.
constexpr std::uint16_t Rena = 0x1c15;
constexpr std::uint32_t MarkLevel = 3;

void PutBytes(std::vector<std::uint8_t>& out, std::uint64_t value, std::size_t size, bool highFirst)
{
    for (std::size_t at = 0; at < size; ++at)
    {
        const std::size_t shift = 8 * (highFirst ? size - 1 - at : at);
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffu));
    }
}

void PutName(std::vector<std::uint8_t>& out, std::string_view name, std::size_t size)
{
    for (std::size_t at = 0; at < size; ++at)
        out.push_back(at < name.size() ? static_cast<std::uint8_t>(name[at]) : std::uint8_t{0});
}

// A B2 reply whose body is a result, three bytes and the dwords from byte 8.
std::vector<std::byte> CastleReply(std::uint8_t subcode, std::initializer_list<std::uint32_t> dwords)
{
    std::vector<std::uint8_t> body{1, 0, 0, 0};
    for (const std::uint32_t dword : dwords)
        PutBytes(body, dword, 4, false);
    return Packets::Castle(subcode, body);
}

std::string Hex(std::string_view text)
{
    std::string hex;
    for (const char letter : text)
        hex += std::format("{:02x}", static_cast<unsigned>(static_cast<unsigned char>(letter)));
    return hex.empty() ? "-" : hex;
}

std::string ButtonText(const Ui::OldButton& button)
{
    return std::format("{},{},{}x{},{},{}", button.base.x, button.base.y, button.base.width, button.base.height,
                       button.base.state, button.pressed);
}

std::string ListText(const Ui::OldList& list, const std::deque<CastleSiege::CastleGuildRow>& rows)
{
    std::string toggled;
    for (const CastleSiege::CastleGuildRow& row : rows)
        toggled += row.toggled != 0 ? '1' : '0';
    return std::format("{}/{} scroll={} state={} thumb={:08x} toggled={}", list.selection, rows.size(), list.scroll,
                       list.base.state, std::bit_cast<std::uint32_t>(list.thumbY), toggled.empty() ? "-" : toggled);
}

std::string DialogText(const Ui::PanelDialogState& dialog)
{
    std::string lines;
    for (std::int32_t line = 0; line < dialog.lineCount; ++line)
        lines += Hex(dialog.lines[static_cast<std::size_t>(line)]) + "/";
    return std::format("{} owner={} flags={:x} lines={}", dialog.opened, static_cast<int>(dialog.owner), dialog.flags,
                       lines.empty() ? "-" : lines);
}

std::string RegistrationText(const CastleSiege::SiegeRegistrationWindow& window)
{
    return std::format("reg={},{},{},{} tab={} state={} registered={} marks={} button={} siege[{}] listed[{}]",
                       window.x, window.y, window.right, window.bottom, window.tab, window.state, window.registered,
                       window.marks, ButtonText(window.button), ListText(window.siegeGuildList, window.siegeGuilds),
                       ListText(window.registeredGuildList, window.registeredGuilds));
}

// The record the window reads for the chosen gate or statue.
std::string RecordText(const CastleSiege::CastleData& data, bool statue)
{
    const std::uint32_t chosen = data.U32(statue ? CastleSiege::SelectedStatueAt : CastleSiege::SelectedGateAt);
    const std::uint32_t at =
        (statue ? CastleSiege::FirstStatueAt : CastleSiege::FirstGateAt) + chosen * CastleSiege::NpcRecordBytes;
    return std::format("[def={} rec={} max={} life={} alive={}]", data.U32(at + CastleSiege::RecordDefense),
                       data.U32(at + CastleSiege::RecordRecovery), data.U32(at + CastleSiege::RecordMaxLife),
                       data.U32(at + CastleSiege::RecordLife),
                       data.bytes.at(at + CastleSiege::RecordAlive - CastleSiege::CastleDataBase));
}

std::string SeniorText(const CastleSiege::CastleSeniorWindow& window, const CastleSiege::CastleData& data,
                       std::int32_t tab)
{
    std::string buttons;
    for (const Ui::OldButton& button : window.buttons)
        buttons += ButtonText(button) + ";";
    return std::format(
        "senior={},{},{},{} tab={} buttons={} taxes={},{} server={},{} money={} chosen={},{} gate{} statue{}", window.x,
        window.y, window.right, window.bottom, tab, buttons, data.U32(CastleSiege::ChaosTaxAt),
        data.U32(CastleSiege::StoreTaxAt), data.U32(CastleSiege::ServerChaosTaxAt),
        data.U32(CastleSiege::ServerStoreTaxAt), data.U64(CastleSiege::CastleMoneyAt),
        data.U32(CastleSiege::SelectedGateAt), data.U32(CastleSiege::SelectedStatueAt), RecordText(data, false),
        RecordText(data, true));
}

std::string HuntText(const CastleSiege::HuntZoneWindow& window)
{
    return std::format("hunt={},{},{},{} mode={} allowed={} fee={} edited={} buttons={};{};{};{}", window.x, window.y,
                       window.right, window.bottom, window.mode, window.allowed, window.fee, window.editedFee,
                       ButtonText(window.commit), ButtonText(window.plus), ButtonText(window.minus),
                       ButtonText(window.enter));
}

std::string StateText(const Kernel::WorldState& world)
{
    const Kernel::HudState& hud = world.Hud();
    const Ui::GameUiState& ui = world.GameUi();
    const Kernel::MouseState& mouse = world.Mouse();
    const CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    return std::format(
        "{} | {} | {} | dialog={} click={},{} onUi={} capture={} list={} npc={},{} font={} colors={:08x},{:08x} "
        "edit={}",
        RegistrationText(castle.registration),
        SeniorText(castle.senior, castle.data, world.Panels().delegated.castleSiegeListMode), HuntText(castle.huntZone),
        DialogText(world.Panels().delegated.panelDialog), mouse.pendingClick ? 1 : 0, mouse.releasedClick ? 1 : 0,
        ui.mouseOnUi, ui.capture, ui.focusedList, ui.npcWindowX, ui.npcWindowY, static_cast<int>(hud.dcFont),
        Render::BitsOf(hud.textColors.text), Render::BitsOf(hud.textColors.background),
        Hex(world.ChatInput().dialogEdit.text.Value()));
}

// The text drawer the windows draw through, with what they ask it to measure.
class CastleTextTap final : public Render::Frame::ITextDrawer
{
public:
    explicit CastleTextTap(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        measured.push_back(Hex(text));
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_inner.Draw(x, y, text, style);
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        m_inner.DrawClippedAtLeft(x, y, text, style);
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        m_inner.DrawBoxed(x, y, text, style, box, clampY);
    }

    mutable std::vector<std::string> measured;

private:
    Render::Frame::ITextDrawer& m_inner;
};

// The texts a window's document shows, as the drawing that is gone put them out, in its order: after.txt holds their
// bytes, and the close help's measure.
class TextsKept
{
public:
    TextsKept(std::vector<std::string>& drawn, std::vector<std::string>& measured)
        : m_drawn(drawn), m_measured(measured)
    {
    }

    void Of(const CastleSiege::CastleRegistrationView& view)
    {
        Boxed(view.title);
        Boxed(view.master);
        Boxed(view.guild);
        for (const CastleSiege::CastleTabView& tab : view.tabs)
            Boxed(tab.label);
        for (const CastleSiege::CastleTextView& line : view.lines)
            Boxed(line.text);
        if (view.list)
        {
            for (const CastleSiege::CastleGuildRowView& row : view.rows)
            {
                Text(row.name);
                for (const CastleSiege::CastleColumnView& column : row.columns)
                    Text(column.text);
            }
        }
        Button(view.button);
        Help(view.closeHelp);
    }

    void Of(const CastleSiege::CastleSeniorView& view)
    {
        Boxed(view.title);
        for (const CastleSiege::CastleTabView& tab : view.tabs)
            Boxed(tab.label);
        const bool npcs = view.page == "puertas" || view.page == "estatuas";
        for (std::size_t line = 0; line < view.lines.size(); ++line)
        {
            const std::string& slot = view.lines[line].slot;
            if (slot == "explicacion-1" || slot == "retiro-1")
                Button(view.buttons[slot == "retiro-1" ? 5 : 4]);
            Boxed(view.lines[line].text);
            if (npcs && line == 0)
                for (std::size_t button = 0; button < 4; ++button)
                    Button(view.buttons[button]);
        }
        if (view.page == "mezcla" || view.page == "sin-permiso")
            Button(view.buttons[6]);
        Help(view.closeHelp);
    }

    void Of(const CastleSiege::CastleHuntView& view)
    {
        Boxed(view.title);
        std::size_t line = 0;
        if (view.mode == "administrador")
        {
            for (; line < view.lines.size() && view.lines[line].slot != "casilla"; ++line)
                Boxed(view.lines[line].text);
            Boxed(view.lines.at(line++).text);
            Text(view.fee);
            Boxed(view.lines.at(line++).text);
            Text(view.edited);
            Text(view.unit);
            for (const std::size_t button : {1u, 2u, 0u})
                Button(view.buttons[button]);
        }
        for (; line < view.lines.size(); ++line)
            Boxed(view.lines[line].text);
        Button(view.buttons[3]);
        Help(view.closeHelp);
    }

private:
    static std::string Bytes(const std::string& utf8)
    {
        return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
    }
    void Put(const std::string& utf8)
    {
        const std::string bytes = Bytes(utf8);
        m_drawn.push_back(bytes.empty() ? "-" : Hex(bytes));
    }
    void Text(const std::string& text)
    {
        if (!text.empty())
            Put(text);
    }
    void Boxed(const Ui::BoxedText& text)
    {
        if (text.boxed)
            Put(text.text);
        else
            Text(text.text);
    }
    void Button(const CastleSiege::CastleButtonView& button)
    {
        if (button.shown)
            Text(button.look.label);
    }
    void Help(const Ui::HelpView& help)
    {
        if (!help.shown)
            return;
        m_measured.push_back(Hex(Bytes(help.text)));
        Put(help.text);
    }

    std::vector<std::string>& m_drawn;
    std::vector<std::string>& m_measured;
};

std::string Joined(const std::vector<std::string>& words)
{
    std::string joined;
    for (const std::string& word : words)
        joined += word + ",";
    return joined.empty() ? "-" : joined;
}
} // namespace

namespace Packets
{
std::vector<std::byte> CastleState(const CastleStateFields& fields)
{
    std::vector<std::uint8_t> body{1, static_cast<std::uint8_t>(fields.state)};
    // Three dates: the year high byte first, then four bytes (month, day, hour, minute).
    constexpr std::array<std::array<std::uint8_t, 4>, 3> Dates{{{12, 1, 20, 0}, {12, 8, 21, 30}, {12, 15, 22, 45}}};
    for (const std::array<std::uint8_t, 4>& date : Dates)
    {
        PutBytes(body, 2026, 2, true);
        body.insert(body.end(), date.begin(), date.end());
    }
    PutName(body, fields.ownerGuild, 8);
    PutName(body, fields.ownerMaster, 10);
    PutBytes(body, fields.remaining, 4, true);
    return Castle(0x00, body);
}

std::vector<std::byte> CastleRegistration(std::uint32_t marks, bool gaveUp)
{
    // The marks at pkt[0xd], high byte first, and whether the guild gave up at pkt[0x11].
    std::vector<std::uint8_t> body(9, 0);
    body[0] = 1;
    PutBytes(body, marks, 4, true);
    body.push_back(gaveUp ? 1 : 0);
    return Castle(0x03, body);
}

std::vector<std::byte> CastleMarks(std::uint32_t marks)
{
    std::vector<std::uint8_t> body(9, 0);
    body[0] = 1;
    PutBytes(body, marks, 4, true);
    return Castle(0x04, body);
}

std::vector<std::byte> CastleBought(std::uint32_t type, std::uint32_t index)
{
    return CastleReply(0x05, {type, index});
}

std::vector<std::byte> CastleRepaired(std::uint32_t type, std::uint32_t index, std::uint32_t life,
                                      std::uint32_t maxLife)
{
    return CastleReply(0x06, {type, index, life, maxLife});
}

std::vector<std::byte> CastleUpgraded(std::uint32_t type, std::uint32_t index, std::uint32_t kind, std::uint32_t value)
{
    return CastleReply(0x07, {type, index, kind, value});
}

std::vector<std::byte> CastleTaxInfo(std::uint8_t chaos, std::uint8_t store, std::uint64_t money)
{
    std::vector<std::uint8_t> body{1, chaos, store};
    PutBytes(body, money, 8, true);
    return Castle(0x08, body);
}

std::vector<std::byte> CastleTaxRate(std::uint8_t kind, std::uint32_t value)
{
    std::vector<std::uint8_t> body{1, kind};
    PutBytes(body, value, 4, true);
    return Castle(0x09, body);
}

std::vector<std::byte> CastleMoneyOut(std::uint64_t money)
{
    std::vector<std::uint8_t> body{1};
    PutBytes(body, money, 8, true);
    return Castle(0x10, body);
}

std::vector<std::byte> CastleHuntGate(bool allowed)
{
    const std::array<std::uint8_t, 2> body{1, static_cast<std::uint8_t>(allowed ? 1 : 0)};
    return Castle(0x1f, body);
}
} // namespace Packets

std::vector<std::byte> CastleNpcs(CastleNpcOptions options)
{
    constexpr std::array<std::uint32_t, 4> GateLives{500000, 800000, 1500000, 3000000};
    constexpr std::array<std::uint32_t, 4> StatueLives{400000, 750000, 1300000, 2500000};
    std::vector<Packets::NpcRecordFields> records;
    for (std::uint32_t at = 0; at < 10; ++at)
    {
        const bool statue = at >= 6;
        const std::uint32_t own = statue ? at - 6 : at;
        const std::uint32_t parts = statue ? 5 : 7;
        const bool fixed = options.level >= 0;
        const std::uint32_t level = fixed ? static_cast<std::uint32_t>(options.level) : own % 4;
        const std::uint32_t maxLife = (statue ? StatueLives : GateLives)[level];
        records.push_back({.type = statue ? CastleSiege::StatueType : CastleSiege::GateType,
                           .index = own + 1,
                           .defense = fixed ? level : (own + 1) % 4,
                           .recovery = statue ? (fixed ? level : (own + 1) % 4) : 0,
                           .maxLife = maxLife,
                           .life = fixed ? maxLife : maxLife / parts * (own + 1),
                           .alive = static_cast<std::uint8_t>(own + 1 == options.dead ? 0 : 1)});
    }
    return Packets::NpcList(1, records);
}

void CastleScene::TheWorld()
{
    m_savedUi = m_world->GameUi();
    m_savedMouse = m_world->Mouse();
    m_savedHud = m_world->Hud();
    m_savedGrids = m_world->NpcGrids();
    m_savedHero = m_world->Hero();
    // By hand: entering through the selection leaves the chaos box empty (FrontEnd/SelectionInventory.cpp); the harness
    // does not go through it, and a cell that is not empty keeps Senior busy.
    for (Kernel::ItemState& cell : m_savedGrids.chaosBox)
    {
        cell.id = Kernel::EmptyOwnItemId;
        cell.occupied = 0;
    }
}

Scenes::GameChatTables CastleScene::ChatTables()
{
    return {.setOptions = &m_data->itemSets->options, .itemSetTables = &*m_data->itemSets};
}

void CastleScene::Hold(Ui::Point point)
{
    MoveTo(static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f, Render::Canvas::Right);
    Run("over");
    Button(Input::MouseButton::Left, true);
    m_held = true;
    Run("held");
}

void CastleScene::Click(Ui::Point point)
{
    static_cast<void>(Play({.gesture = Gesture::Left,
                            .canvas = Render::Canvas::Right,
                            .reference = {static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f},
                            .note = "click"}));
}

void CastleScene::Clear()
{
    Kernel::WorldState& world = *m_world;
    if (m_held)
    {
        Button(Input::MouseButton::Left, false);
        m_held = false;
    }
    MoveTo(100.5f, 100.5f, Render::Canvas::Right);
    world.Panels() = Ui::PanelState{};
    world.Dialogs() = Ui::DialogState{};
    world.DialogBox() = Ui::DialogBoxState{};
    world.ChatInput().dialogEdit.text.Clear();
    world.ChatInput().dialogEdit.draws = 0;
    world.ChatInput().focus = Ui::ChatFocus::Game;
    CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    castle.data = {};
    castle.registration = {};
    castle.huntZone = {};
    castle.senior = {};
    for (Ui::OpenWindowZones& zones : castle.windowZones)
        zones.Opened();
    world.Cursor().count = 0;
    world.Inventory().ClearForInventoryReply();
    Run("cleared");
    world.GameUi() = m_savedUi;
    world.Mouse() = m_savedMouse;
    world.Hud() = m_savedHud;
    world.NpcGrids() = m_savedGrids;
    // A press that walks the hero leaves him elsewhere: each stretch starts where the first one did. A hero who did
    // not walk is left alone (putting his angle back would send his idle action again).
    Kernel::ActorState& hero = world.Hero();
    if (hero.cellX != m_savedHero.cellX || hero.cellY != m_savedHero.cellY || hero.movement != m_savedHero.movement)
    {
        hero.position = m_savedHero.position;
        hero.angles = m_savedHero.angles;
        hero.path = m_savedHero.path;
        hero.targetX = m_savedHero.targetX;
        hero.targetY = m_savedHero.targetY;
        hero.cellX = m_savedHero.cellX;
        hero.cellY = m_savedHero.cellY;
        hero.movement = m_savedHero.movement;
        hero.movementPhase = m_savedHero.movementPhase;
    }
    hero.guildStatus = 0xff;
    hero.word1f2 = 0xffff;
    world.OwnCharacter().level = 0;
    world.OwnCharacter().zen = 0;
    inputs = {};
}

void CastleScene::TheGuild(std::uint8_t status, std::string_view alliance)
{
    struct Adapter
    {
        Kernel::WorldState& world;
        [[nodiscard]] Guild::GuildState& Guild() const
        {
            return world.States().guild;
        }
    } adapter{*m_world};
    JoinTheGuild(adapter, status, alliance, 0);
}

void CastleScene::TheZen(std::uint32_t zen)
{
    m_world->OwnCharacter().zen = zen;
}

BatchHandOff CastleScene::Entry() const
{
    const bool beside = (OpenPanels() & Ui::InventoryPanel) != 0;
    return {.color = {1.0f, 1.0f, 1.0f, 1.0f},
            .blend = beside ? Render::BlendMode::Alpha : Render::BlendMode::Opaque,
            .alphaTest = beside,
            .texture = true};
}

CastleDrawn CastleScene::DrawThePiece(Core::PixelSize screen, const CastleSiege::CastlePorts* ports)
{
    Kernel::WorldState& world = *m_world;
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    DialogTextTap drawn{drawer};
    CastleTextTap text{drawn};
    sprites.Begin(screen);
    const BatchHandOff entry = Entry();
    sprites.SetBlend(entry.blend);
    sprites.SetColor(entry.color);
    Ui::GameHudContext context = HudContextOf(world, random, sound, sprites, text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.mouse = inputs.mouse;
    CastleDrawn piece;
    Ui::IPanel* windows = world.PanelTable().WindowOf(Ui::CastleSiegePanel);
    EXPECT_NE(windows, nullptr);
    if (windows == nullptr)
        return piece;
    TextsKept texts(drawn.drawn, text.measured);
    CastleSiege::CastlePorts kept;
    kept.show = [&texts](CastleSiege::CastleLayer layer, const CastleSiege::CastleViews& views)
    {
        if (layer == CastleSiege::CastleLayer::Registration)
            texts.Of(*views.registration);
        else if (layer == CastleSiege::CastleLayer::Hunt)
            texts.Of(*views.hunt);
        else
            texts.Of(*views.senior);
        return true;
    };
    CastleSiege::CastleSiegeState& castle = world.States().castleSiege;
    const CastleSiege::CastlePorts* const games = castle.windowPorts;
    castle.windowPorts = ports != nullptr ? ports : &kept;
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        Ui::PanelRegistry panels(world, random);
        const auto done = windows->Draw(Ui::CastleSiegePanel, context, panels);
        EXPECT_TRUE(done.HasValue()) << done.Error();
    }
    castle.windowPorts = games;
    const auto nameOf = [&store](std::optional<Render::TextureSlot> slot) { return InventoryTextureName(store, slot); };
    piece.vertices = VerticesOf(sprites, nameOf);
    piece.out = HandOffOf(sprites);
    piece.after = std::format("rand={:08x} {} measured={} texts={}", random.State(), StateText(world),
                              Joined(text.measured), Joined(drawn.drawn));
    return piece;
}

std::string CastleProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    std::string chaos;
    for (std::size_t cell = 0; cell < world.NpcGrids().chaosBox.size(); ++cell)
    {
        if (world.NpcGrids().chaosBox[cell].id != Kernel::EmptyOwnItemId)
            chaos += std::format("{}:{:04x},", cell, world.NpcGrids().chaosBox[cell].id);
    }
    return std::format("open={:08x} {} cursor={} chaos={}", scene.OpenPanels(), StateText(world), world.Cursor().count,
                       chaos.empty() ? "-" : chaos);
}

namespace
{
CastleScene& Of(GuiScene& scene)
{
    return dynamic_cast<CastleScene&>(scene);
}

using Setup = std::function<void(CastleScene&)>;

void Add(std::vector<CastleState>& states, std::string name, Setup setup, std::string sameAs = {})
{
    states.push_back({.name = std::move(name),
                      .open =
                          [setup = std::move(setup)](GuiScene& base)
                      {
                          CastleScene& scene = Of(base);
                          scene.Clear();
                          setup(scene);
                      },
                      .sameAs = std::move(sameAs)});
}

// The setup with the mouse at `point` when it draws.
Setup Over(Setup setup, Ui::Point point)
{
    return [setup = std::move(setup), point](CastleScene& scene)
    {
        setup(scene);
        scene.inputs.mouse = point;
    };
}

// The registration window.
struct Registration
{
    std::int8_t state = 1;
    std::int32_t tab = 0;
    std::uint8_t post = MasterPost;
    std::string_view alliance = "";
    std::string_view ownerGuild = "Teros";
    std::string_view ownerMaster = "Ceibo";
    bool registered = false;
    // The marks the server keeps, and the marks in the inventory.
    std::uint32_t serverMarks = 0;
    std::uint32_t inventoryMarks = 0;
    std::int32_t guilds = 0;
};

// The tab's middle: x 465 + 54 per tab, y 91 to 106.
Ui::Point RegistrationTab(std::int32_t tab)
{
    return {465 + 54 * tab + 27, 99};
}

void PutMarks(CastleScene& scene, std::uint32_t marks)
{
    constexpr std::uint32_t Most = 100;
    for (std::size_t cell = 0; marks > 0; ++cell)
    {
        const std::uint32_t here = std::min(marks, Most);
        PutInventoryItem(scene.MutableWorld(), cell, Rena, 1, 1, static_cast<std::uint8_t>(here), MarkLevel);
        marks -= here;
    }
}

// B4 or B5, by the state: `count` guilds, every third one the hero's.
void TheGuildList(CastleScene& scene, std::int8_t state, std::int32_t count)
{
    std::vector<std::string> names;
    for (std::int32_t at = 0; at < count; ++at)
        names.push_back(at % 3 == 0 ? std::string("Talas") : std::format("Gremio{:02}", at));
    if (state == 5 || state == 6)
    {
        std::vector<Packets::RegisteredGuildFields> guilds;
        for (std::int32_t at = 0; at < count; ++at)
            guilds.push_back({.first = static_cast<std::uint8_t>(at % 2),
                              .second = static_cast<std::uint8_t>(at % 4 == 0 ? 1 : 0),
                              .name = names[static_cast<std::size_t>(at)]});
        scene.Packet(Packets::RegisteredGuildList(1, guilds));
        return;
    }
    std::vector<Packets::SiegeGuildFields> guilds;
    for (std::int32_t at = 0; at < count; ++at)
        guilds.push_back({.name = names[static_cast<std::size_t>(at)],
                          .marks = static_cast<std::uint32_t>(at * 7 + 1),
                          .first = static_cast<std::uint8_t>(at % 2),
                          .second = static_cast<std::uint8_t>(at % 10)});
    scene.Packet(Packets::SiegeGuildList(1, guilds));
}

Setup Registering(Registration wanted)
{
    return [wanted](CastleScene& scene)
    {
        scene.TheGuild(wanted.post, wanted.alliance);
        scene.Packet(Packets::CastleState(
            {.state = wanted.state, .ownerGuild = wanted.ownerGuild, .ownerMaster = wanted.ownerMaster}));
        if (wanted.registered)
            scene.Packet(Packets::CastleRegistration(wanted.serverMarks, false));
        PutMarks(scene, wanted.inventoryMarks);
        if (wanted.tab != 0)
            scene.Click(RegistrationTab(wanted.tab));
        if (wanted.guilds != 0)
            TheGuildList(scene, wanted.state, wanted.guilds);
    };
}

// The list's points: it spans x 470 to 626 and y 125 to 359, its bar from x 616, and a row is 13 high.
constexpr Ui::Point ListMiddle{540, 250};
constexpr Ui::Point ListUpArrow{620, 130};

// The list scrolled `notches` of the wheel up, over its middle.
Setup Wheeled(Setup setup, float notches)
{
    return [setup = std::move(setup), notches](CastleScene& scene)
    {
        setup(scene);
        static_cast<void>(scene.Play({.gesture = Gesture::Wheel,
                                      .canvas = Render::Canvas::Right,
                                      .reference = {540.5f, 250.5f},
                                      .note = "wheel",
                                      .notches = notches}));
    };
}

Setup Clicked(Setup setup, Ui::Point point)
{
    return [setup = std::move(setup), point](CastleScene& scene)
    {
        setup(scene);
        scene.Click(point);
    };
}

// The state whose picture and packets a page of this state repeats; empty, none.
std::string_view SamePageAs(int state, std::int32_t tab)
{
    if (state == 0 && tab < 2)
        return tab == 0 ? "registro--1-estado" : "registro--1-registrar";
    if (tab != 2)
        return {};
    if (state == 0 || state == 2 || state == 4 || state == 7 || state == 9)
        return "registro--1-lista";
    return state == 6 ? "registro-5-lista" : std::string_view{};
}

void AddTheRegistrationPages(std::vector<CastleState>& states)
{
    constexpr std::array<std::string_view, 3> Pages{"estado", "registrar", "lista"};
    for (int state = -1; state <= 9; ++state)
    {
        for (std::int32_t tab = 0; tab < 3; ++tab)
        {
            Add(states, std::format("registro-{}-{}", state, Pages[static_cast<std::size_t>(tab)]),
                Registering({.state = static_cast<std::int8_t>(state), .tab = tab}),
                std::string{SamePageAs(state, tab)});
        }
    }
}

void AddTheRegistrationCases(std::vector<CastleState>& states)
{
    Add(states, "registro-dueno-desconocido", Registering({.ownerGuild = "", .ownerMaster = ""}));
    Add(states, "registro-sin-maestro-estado", Registering({.post = 0}), "registro-1-estado");
    Add(states, "registro-1-no-maestro", Registering({.tab = 1, .post = 0}));
    Add(states, "registro-1-ya-registrado", Registering({.tab = 1, .registered = true}));
    Add(states, "registro-1-gremio-dueno", Registering({.tab = 1, .alliance = "Teros"}));
    Add(states, "registro-1-lista-registrado", Registering({.tab = 2, .registered = true}));
    for (const std::uint32_t marks : {0u, 1u, 200u})
    {
        Add(states, std::format("registro-3-{}-marcas", marks),
            Registering({.state = 3, .tab = 1, .registered = true, .serverMarks = 37, .inventoryMarks = marks}));
    }
    for (const std::int8_t state : {std::int8_t{1}, std::int8_t{5}})
    {
        for (const std::int32_t guilds : {3, 40})
        {
            Add(states, std::format("registro-{}-lista-{}", state, guilds),
                Registering({.state = state, .tab = 2, .registered = true, .guilds = guilds}));
        }
    }
    Add(states, "registro-3-lista-40-baja",
        Registering({.state = 3, .tab = 2, .post = 0, .registered = true, .guilds = 40}));
}

void AddTheRegistrationMouse(std::vector<CastleState>& states)
{
    const Setup long5 = Registering({.state = 5, .tab = 2, .registered = true, .guilds = 40});
    Add(states, "registro-5-lista-40-rueda", Wheeled(long5, -2.0f));
    // The row drawn fifth from the top of the eighteen.
    // The registered list marks its own guild's row, not the chosen one.
    Add(states, "registro-5-lista-40-fila", Clicked(long5, {540, 181}), "registro-5-lista-40");
    // In state 1 only the hero's guild rows are drawn, from the bottom of the list.
    Add(states, "registro-1-lista-40-fila",
        Clicked(Registering({.state = 1, .tab = 2, .registered = true, .guilds = 40}), {540, 345}));
    Add(states, "a-mano-registro-5-lista-40-flecha",
        [long5](CastleScene& scene)
        {
            long5(scene);
            // By hand: the button down over the bar's up arrow.
            scene.MutableWorld().Mouse().pendingClick = true;
            scene.inputs.mouse = ListUpArrow;
        });
    Add(states, "registro-5-lista-40-encima", Over(long5, ListMiddle), "registro-5-lista-40");
    const Setup give = Registering({.state = 1, .tab = 2, .registered = true});
    Add(states, "registro-rendirse-encima", Over(give, {545, 376}));
    Add(states, "registro-registrar-encima", Over(Registering({.tab = 1}), {545, 124}));
    Add(states, "registro-marca-encima",
        Over(Registering({.state = 3, .tab = 1, .registered = true, .inventoryMarks = 1}), {545, 208}));
    for (std::int32_t tab = 0; tab < 3; ++tab)
        Add(states, std::format("registro-solapa-{}-encima", tab), Over(Registering({}), RegistrationTab(tab)),
            "registro-1-estado");
    Add(states, "registro-ayuda-de-cerrar", Over(Registering({}), {487, 407}));
}

// The Castle Senior's window.
struct Senior
{
    std::int32_t tab = 0;
    std::uint8_t post = MasterPost;
    CastleNpcOptions npcs{};
    // The icon clicked, from 0; -1, none.
    std::int32_t chosen = -1;
    std::uint8_t chaos = 1;
    std::uint8_t store = 2;
    std::uint64_t money = 123456;
};

constexpr std::array<Ui::Point, 6> GateIcons{{{532, 122}, {514, 170}, {550, 170}, {498, 222}, {532, 222}, {566, 222}}};
constexpr std::array<Ui::Point, 4> StatueIcons{{{532, 107}, {532, 152}, {514, 197}, {550, 197}}};

// The tab's middle: x 465 + 40 per tab, y 50 to 65.
Ui::Point SeniorTab(std::int32_t tab)
{
    return {465 + 40 * tab + 20, 58};
}

Setup Seniority(Senior wanted)
{
    return [wanted](CastleScene& scene)
    {
        scene.TheGuild(wanted.post, "");
        constexpr std::array<std::uint8_t, 1> ClosesWithChaos{1};
        scene.Packet(Packets::NpcTalk(TalkCastleSenior, ClosesWithChaos));
        scene.Packet(CastleNpcs(wanted.npcs));
        scene.Packet(Packets::CastleTaxInfo(wanted.chaos, wanted.store, wanted.money));
        if (wanted.tab != 0)
            scene.Click(SeniorTab(wanted.tab));
        if (wanted.chosen >= 0)
        {
            const auto at = static_cast<std::size_t>(wanted.chosen);
            const Ui::Point icon = wanted.tab == 1 ? StatueIcons.at(at) : GateIcons.at(at);
            scene.Click({icon.x + 12, icon.y + 12});
        }
    };
}

// The buttons the draw places at x 450: repair (or buy), the three upgrades; apply and withdraw; the craft's.
struct SeniorButton
{
    std::string_view name;
    Senior window;
    Ui::Point middle;
};

std::vector<SeniorButton> SeniorButtons()
{
    return {{"reparar", {}, {544, 289}},
            {"comprar", {.npcs = {.dead = 1}}, {544, 261}},
            {"vida", {}, {589, 353}},
            {"defensa", {}, {589, 371}},
            {"estatua-reparar", {.tab = 1}, {544, 304}},
            {"estatua-vida", {.tab = 1}, {589, 353}},
            {"estatua-defensa", {.tab = 1}, {589, 371}},
            {"estatua-recuperacion", {.tab = 1}, {589, 389}},
            {"aplicar", {.tab = 2}, {544, 189}},
            {"retirar", {.tab = 2}, {544, 329}},
            {"mezclar", {.tab = 3}, {351, 289}}};
}

void AddTheSeniorNpcs(std::vector<CastleState>& states)
{
    for (std::int32_t tab = 0; tab < 2; ++tab)
    {
        const std::string_view kind = tab == 0 ? "puerta" : "estatua";
        const std::int32_t count = tab == 0 ? 6 : 4;
        for (std::int32_t chosen = 0; chosen < count; ++chosen)
        {
            Add(states, std::format("senior-{}-{}", kind, chosen + 1), Seniority({.tab = tab, .chosen = chosen}));
        }
        Add(states, std::format("senior-{}-1-muerta", kind), Seniority({.tab = tab, .npcs = {.dead = 1}, .chosen = 0}));
        Add(states, std::format("senior-{}-3-muerta", kind), Seniority({.tab = tab, .npcs = {.dead = 3}}));
        for (std::int32_t level = 0; level < 4; ++level)
        {
            Add(states, std::format("senior-{}-nivel-{}", kind, level),
                Seniority({.tab = tab, .npcs = {.level = level}}));
        }
    }
}

void AddTheSeniorButtons(std::vector<CastleState>& states)
{
    for (const SeniorButton& button : SeniorButtons())
    {
        const std::string name = std::format("senior-{}", button.name);
        const Setup plain = Seniority(button.window);
        Add(states, name + "-encima", Over(plain, button.middle));
        Add(states, name + "-apretado",
            [plain, middle = button.middle](CastleScene& scene)
            {
                plain(scene);
                scene.Hold(middle);
                scene.inputs.mouse = middle;
            });
    }
}

// The four tax arrows: chaos up and down, store up and down, 13 square from x 607.
constexpr std::array<Ui::Point, 4> TaxArrows{{{607, 87}, {607, 99}, {607, 112}, {607, 124}}};

// By hand: the draw reads the click and the release of this frame.
Setup Arrow(Setup setup, Ui::Point arrow, bool released)
{
    return [setup = std::move(setup), arrow, released](CastleScene& scene)
    {
        setup(scene);
        scene.MutableWorld().Mouse().pendingClick = !released;
        scene.MutableWorld().Mouse().releasedClick = released;
        scene.inputs.mouse = {arrow.x + 6, arrow.y + 6};
    };
}

void AddTheSeniorTaxes(std::vector<CastleState>& states)
{
    for (const std::uint8_t tax : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{3}})
    {
        const Setup plain = Seniority({.tab = 2, .chaos = tax, .store = tax});
        Add(states, std::format("senior-impuestos-{}", tax), plain);
        for (std::size_t arrow = 0; arrow < TaxArrows.size(); ++arrow)
        {
            Add(states, std::format("a-mano-senior-impuestos-{}-flecha-{}", tax, arrow),
                Arrow(plain, TaxArrows[arrow], false));
            // Releasing the arrow that would pass the end changes nothing.
            const bool stuck = tax == (arrow % 2 == 0 ? 3 : 0);
            const std::string same = stuck ? std::format("senior-impuestos-{}", tax) : std::string{};
            Add(states, std::format("a-mano-senior-impuestos-{}-flecha-{}-suelta", tax, arrow),
                Arrow(plain, TaxArrows[arrow], true), same);
        }
    }
    Add(states, "senior-dinero-0", Seniority({.tab = 2, .money = 0}));
    Add(states, "senior-dinero-8589934592", Seniority({.tab = 2, .money = std::uint64_t{1} << 33u}));
}

void AddTheSeniorRest(std::vector<CastleState>& states)
{
    Add(states, "senior-sin-maestro", Seniority({.post = 0}));
    Add(states, "senior-mezcla", Seniority({.tab = 3}));
    Add(states, "senior-mezcla-sin-maestro", Seniority({.tab = 3, .post = 0}));
    Add(states, "a-mano-senior-mezcla-con-items",
        [](CastleScene& scene)
        {
            Seniority({.tab = 3})(scene);
            // By hand: two cells of the chaos box's grid taken, one with a warning.
            auto& grid = scene.MutableWorld().NpcGrids().chaosBox;
            grid[0].id = 0x1c15;
            grid[9].id = 0x1c15;
            grid[9].warning = 2;
        });
    for (std::int32_t tab = 0; tab < 4; ++tab)
        Add(states, std::format("senior-solapa-{}-encima", tab), Over(Seniority({}), SeniorTab(tab)),
            "senior-puerta-1");
    Add(states, "senior-ayuda-de-cerrar", Over(Seniority({}), {487, 407}));
    Add(states, "senior-mezcla-ayuda-de-cerrar", Over(Seniority({.tab = 3}), {294, 407}));
}

// The hunting ground's window.
struct Hunt
{
    std::uint8_t mode = 1;
    bool allowed = true;
    std::uint32_t fee = 50000;
    std::uint32_t max = 300000;
    std::uint32_t zen = 90000;
};

Setup Hunting(Hunt wanted)
{
    return [wanted](CastleScene& scene)
    {
        scene.TheZen(wanted.zen);
        scene.Packet(Packets::HuntZone(wanted.mode, wanted.allowed, wanted.fee, wanted.max, 10000));
    };
}

void AddTheHunt(std::vector<CastleState>& states)
{
    Add(states, "a-mano-caza-modo-0",
        [](CastleScene& scene)
        {
            // By hand: a B9 03 with mode 0 opens no window.
            scene.MutableWorld().Panels().delegated.secondCastleSiege = 1;
        });
    Add(states, "caza-1-con-zen", Hunting({}));
    Add(states, "caza-1-zen-justo", Hunting({.zen = 50000}), "caza-1-con-zen");
    Add(states, "caza-1-sin-zen", Hunting({.zen = 49999}));
    Add(states, "caza-1-cerrada", Hunting({.allowed = false}));
    Add(states, "caza-2", Hunting({.mode = 2}));
    Add(states, "caza-3", Hunting({.mode = 3}));
    Add(states, "caza-3-cerrada", Hunting({.mode = 3, .allowed = false}));
    Add(states, "caza-3-precio-0", Hunting({.mode = 3, .fee = 0}));
    Add(states, "caza-3-precio-maximo", Hunting({.mode = 3, .fee = 300000}));
    Add(states, "caza-1-entrar-encima", Over(Hunting({}), {545, 104}));
    Add(states, "caza-1-entrar-apretado",
        [](CastleScene& scene)
        {
            Hunting({.zen = 0})(scene);
            scene.Hold({545, 104});
            scene.inputs.mouse = {545, 104};
        });
    const std::array<std::pair<std::string_view, Ui::Point>, 4> Buttons{
        {{"aplicar", {545, 237}}, {"mas", {578, 191}}, {"menos", {578, 211}}, {"entrar", {545, 338}}}};
    for (const auto& [name, middle] : Buttons)
    {
        Add(states, std::format("caza-3-{}-encima", name), Over(Hunting({.mode = 3}), middle));
        Add(states, std::format("caza-3-{}-apretado", name),
            [at = middle](CastleScene& scene)
            {
                Hunting({.mode = 3})(scene);
                scene.Hold(at);
                scene.inputs.mouse = at;
            });
    }
    Add(states, "caza-ayuda-de-cerrar", Over(Hunting({}), {487, 407}));
}
// Each window with the panels' dialog open over it, which the windows do not draw.
void AddTheDialogs(std::vector<CastleState>& states)
{
    Add(states, "registro-dialogo-de-rendirse", Clicked(Registering({.tab = 2, .registered = true}), {545, 376}),
        "registro-1-lista-registrado");
    Add(states, "senior-dialogo", Clicked(Seniority({.npcs = {.dead = 1}, .chosen = 0}), {544, 261}),
        "senior-puerta-1-muerta");
    Add(states, "caza-dialogo", Clicked(Hunting({.zen = 0}), {545, 104}), "caza-1-sin-zen");
}
} // namespace

std::span<const CastleState> CastleHandSetStates()
{
    static const std::vector<CastleState> States = []
    {
        const auto inTab = [](Setup opened, std::int32_t tab)
        {
            return [opened = std::move(opened), tab](CastleScene& scene)
            {
                opened(scene);
                scene.MutableWorld().Panels().delegated.castleSiegeListMode = tab;
            };
        };
        std::vector<CastleState> states;
        Add(states, "a-mano-senior-prohibida-abierta", inTab(Seniority({.post = 0}), 2));
        Add(states, "a-mano-senior-sin-solapa", inTab(Seniority({}), 4));
        Add(states, "a-mano-senior-sin-solapa-ayuda", inTab(Over(Seniority({}), {487, 407}), 4));
        Add(states, "a-mano-senior-registros-cambiados",
            [](CastleScene& scene)
            {
                Seniority({})(scene);
                auto& data = scene.MutableWorld().States().castleSiege.data;
                data.SetU32(CastleSiege::FirstGateAt + CastleSiege::NpcRecordBytes, 7);
                data.SetU32(CastleSiege::FirstGateAt + 2 * CastleSiege::NpcRecordBytes, CastleSiege::StatueType);
            });
        return states;
    }();
    return States;
}

std::span<const CastleState> CastleStates()
{
    static const std::vector<CastleState> States = []
    {
        std::vector<CastleState> states;
        AddTheRegistrationPages(states);
        AddTheRegistrationCases(states);
        AddTheRegistrationMouse(states);
        AddTheSeniorNpcs(states);
        AddTheSeniorButtons(states);
        AddTheSeniorTaxes(states);
        AddTheSeniorRest(states);
        AddTheHunt(states);
        AddTheDialogs(states);
        return states;
    }();
    return States;
}
} // namespace Client::Tests
