#include "support/NoticeScenes.h"

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Chat/ChatViews.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Events/Crywolf/CrywolfContract.h"
#include "Events/Crywolf/CrywolfFill.h"
#include "Events/EventNoticeFill.h"
#include "Events/EventNoticeView.h"
#include "Events/EventsState.h"
#include "Core/Windows1252BestFit.h"
#include "Guild/GuildState.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Party/PartyView.h"
#include "PersonalShop/ShopSignsView.h"
#include "Protocol/Outgoing.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/TextStyle.h"
#include "Session/MapLoad.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Social/DuelView.h"
#include "Hud/GameUi.h"
#include "Ui/UiCanvas.h"
#include "Ui/GameHudContext.h"
#include "Ui/SlidesView.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/HudNoticeScenes.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"
#include "CastleSiege/SiegeView.h"
#include "Chat/BubblesView.h"
#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Events/EventMapObject.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Ui/GameUiContext.h"
#include "scenes/test_game_t16_support.h"
#include "support/EventMaps.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/FrontEndScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <format>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Client::Tests
{
namespace Packets
{
namespace
{
void PutDword(std::vector<std::uint8_t>& body, std::uint32_t value)
{
    for (const unsigned shift : {0u, 8u, 16u, 24u})
        body.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffu));
}
} // namespace

std::vector<std::byte> CrywolfStage(std::uint8_t state, std::uint8_t stage)
{
    const std::array<std::uint8_t, 2> body{state, stage};
    return Crywolf(0x00, body);
}

std::vector<std::byte> CrywolfAltars(std::uint32_t light, std::span<const std::uint8_t> altars)
{
    std::vector<std::uint8_t> body;
    PutDword(body, light);
    body.insert(body.end(), altars.begin(), altars.end());
    return Crywolf(0x02, body);
}

std::vector<std::byte> CrywolfTimer(std::uint8_t minutes)
{
    const std::array<std::uint8_t, 2> body{0, minutes};
    return Crywolf(0x04, body);
}

std::vector<std::byte> CrywolfBoss(std::uint32_t life, std::uint8_t count)
{
    std::vector<std::uint8_t> body;
    PutDword(body, life);
    body.push_back(count);
    return Crywolf(0x05, body);
}

std::vector<std::byte> CrywolfRank(std::uint8_t rank, std::uint32_t experience)
{
    std::vector<std::uint8_t> body{rank, 0, 0, 0};
    PutDword(body, experience);
    return Crywolf(0x07, body);
}

std::vector<std::byte> CrywolfRanking(std::span<const Ranked> places)
{
    std::vector<std::uint8_t> body{static_cast<std::uint8_t>(places.size())};
    for (const Ranked& one : places)
    {
        std::vector<std::uint8_t> record(0x14, 0);
        record[0] = one.place;
        for (std::size_t at = 0; at < one.name.size() && at < 10; ++at)
            record[1 + at] = static_cast<std::uint8_t>(one.name[at]);
        for (std::size_t at = 0; at < 4; ++at)
            record[0x0c + at] = static_cast<std::uint8_t>((one.score >> (8 * at)) & 0xffu);
        record[0x10] = one.classByte;
        body.insert(body.end(), record.begin(), record.end());
    }
    return Crywolf(0x08, body);
}

std::vector<std::byte> CrywolfContractResult(std::uint8_t result, std::uint8_t value, std::uint16_t key)
{
    const std::array<std::uint8_t, 4> body{result, value, static_cast<std::uint8_t>(key >> 8),
                                           static_cast<std::uint8_t>(key & 0xffu)};
    return Crywolf(0x03, body);
}
} // namespace Packets

namespace
{
constexpr std::uint32_t Seed = 0x5eed0c1fu;
constexpr Render::Color SeededColor{0.25f, 0.5f, 0.75f, 0.5f};

// What a frame draws on: a batch, the fake letters and each text drawn.
struct Canvas2d
{
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    TextTap text{drawer};

    [[nodiscard]] std::vector<DrawnVertex> Vertices()
    {
        return VerticesOf(sprites, [this](std::optional<Render::TextureSlot> slot)
                          { return InventoryTextureName(store, slot); });
    }
};

// This install's Text.bmd holds none of Crywolf's lines (1948..2010): stand-ins, accented, with the two formats.
std::map<std::size_t, std::string> CrywolfTexts()
{
    constexpr std::size_t First = 1948;
    constexpr std::size_t Last = 2010;
    std::map<std::size_t, std::string> texts;
    for (std::size_t index = First; index <= Last; ++index)
        texts[index] = std::format("Se\xF1or {}", index);
    texts[1948] = "Monstruos: %d";
    texts[2006] = "\xC1ngel, quedan %d contratos";
    return texts;
}

std::string DcOf(const Kernel::HudState& hud)
{
    return std::format("font={} colors={:08x},{:08x} measure={}x{} durability={}", static_cast<int>(hud.dcFont),
                       Render::BitsOf(hud.textColors.text), Render::BitsOf(hud.textColors.background),
                       hud.arrowsTextWidth, hud.arrowsTextHeight, static_cast<int>(hud.durabilityWarning));
}

// Where the frame stands at a seam.
struct Seam
{
    std::size_t at = 0;
    BatchHandOff handOff{};
    std::uint32_t random = 0;
    std::string dc;
    std::string texts;
};

Seam SeamOf(Canvas2d& canvas, const Kernel::HudState& hud)
{
    return {.at = canvas.sprites.Vertices().size(),
            .handOff = HandOffOf(canvas.sprites),
            .random = canvas.random.State(),
            .dc = DcOf(hud),
            .texts = canvas.text.Take()};
}

struct Seams
{
    std::optional<Seam> in;
    std::optional<Seam> out;
    std::optional<Seam> next;
};

// The scene's documents hidden while the HUD draws on a batch of its own, each back on destruction.
class SilencedPorts
{
public:
    explicit SilencedPorts(Session::RuntimeStates& runtime)
        : m_runtime(runtime), m_party(runtime.partyWindow.ports), m_duel(runtime.social.duelPorts),
          m_chat(runtime.chat.ports), m_bubbles(runtime.chat.bubblePorts), m_siege(runtime.castleSiege.siegePorts),
          m_guild(runtime.guild.ports), m_notices(runtime.events.noticePorts)
    {
        runtime.partyWindow.ports = {};
        runtime.social.duelPorts = {};
        runtime.chat.ports = {};
        runtime.chat.bubblePorts = {};
        runtime.castleSiege.siegePorts = nullptr;
        runtime.guild.ports = nullptr;
        runtime.events.noticePorts = nullptr;
    }
    ~SilencedPorts()
    {
        m_runtime.partyWindow.ports = m_party;
        m_runtime.social.duelPorts = m_duel;
        m_runtime.chat.ports = m_chat;
        m_runtime.chat.bubblePorts = m_bubbles;
        m_runtime.castleSiege.siegePorts = m_siege;
        m_runtime.guild.ports = m_guild;
        m_runtime.events.noticePorts = m_notices;
    }
    SilencedPorts(const SilencedPorts&) = delete;
    SilencedPorts& operator=(const SilencedPorts&) = delete;
    SilencedPorts(SilencedPorts&&) = delete;
    SilencedPorts& operator=(SilencedPorts&&) = delete;

private:
    Session::RuntimeStates& m_runtime;
    Party::PartyPorts m_party;
    decltype(Session::RuntimeStates{}.social.duelPorts) m_duel;
    Chat::ChatPorts m_chat;
    Chat::BubblePorts m_bubbles;
    const CastleSiege::SiegePorts* m_siege;
    const Guild::GuildPorts* m_guild;
    const Events::NoticePorts* m_notices;
};

// What the draw writes in the world, put back after a run of which only the hand-off is kept.
class Rewound
{
public:
    explicit Rewound(Kernel::WorldState& world)
        : m_world(world), m_crywolf(world.Crywolf()), m_hud(world.Hud()), m_battle(world.GuildBattle()),
          m_mouse(world.Mouse()), m_object(world.States().events.eventObject),
          m_area(world.States().events.chaosCastleArea)
    {
    }
    ~Rewound()
    {
        m_world.Crywolf() = m_crywolf;
        m_world.Hud() = m_hud;
        m_world.GuildBattle() = m_battle;
        m_world.Mouse() = m_mouse;
        m_world.States().events.eventObject = m_object;
        m_world.States().events.chaosCastleArea = m_area;
    }
    Rewound(const Rewound&) = delete;
    Rewound& operator=(const Rewound&) = delete;
    Rewound(Rewound&&) = delete;
    Rewound& operator=(Rewound&&) = delete;

private:
    Kernel::WorldState& m_world;
    Kernel::CrywolfGlobals m_crywolf;
    Kernel::HudState m_hud;
    Kernel::GuildBattle m_battle;
    Kernel::MouseState m_mouse;
    std::optional<Events::EventMapObject> m_object;
    std::uint8_t m_area;
};

void SeedTheBatch(Canvas2d& canvas, Kernel::HudState& hud)
{
    canvas.sprites.SetBlend(Render::BlendMode::Additive);
    canvas.sprites.SetColor(SeededColor);
    hud.dcFont = Render::Text::FontKind::BigBold;
    hud.textColors = {.text = Render::PackedColor{0x11223344u}, .background = Render::PackedColor{0x55667788u}};
}

std::uint32_t CountedFrom(const Kernel::WorldState& world, NoticePiece piece)
{
    if (piece == NoticePiece::EventObject)
    {
        const auto& object = world.States().events.eventObject;
        return object ? static_cast<std::uint32_t>(object->field0c) : 0u;
    }
    return static_cast<std::uint32_t>(world.Crywolf().ui.dword7239f4);
}

std::string HexOf(const char* bytes, std::size_t size)
{
    std::string hex;
    for (std::size_t at = 0; at < size; ++at)
        hex += std::format("{:02x}", static_cast<std::uint8_t>(bytes[at]));
    return hex;
}

// A C string's bytes in hex, up to its zero.
template <std::size_t Size> std::string LineOf(const std::array<char, Size>& text)
{
    const auto end = std::ranges::find(text, '\0');
    return HexOf(text.data(), static_cast<std::size_t>(end - text.begin()));
}

std::string CrywolfText(const Kernel::CrywolfGlobals& crywolf)
{
    const Kernel::CrywolfInterface& ui = crywolf.ui;
    std::string names;
    for (const auto& name : ui.rankingNames)
        names += LineOf(name) + ",";
    std::string classes;
    for (const std::uint8_t one : ui.rankingClasses)
        classes += std::format("{},", static_cast<int>(one));
    std::string points;
    for (const std::int32_t one : ui.dwords6c73e0)
        points += std::format("{},", one);
    std::string altars;
    for (const std::uint8_t one : ui.altars)
        altars += std::format("{:02x}", static_cast<int>(one));
    return std::format(
        "crywolf={},{} a40={:08x} a3d={} a44={} lines={}/{} ca0={} bec={} bd8={} bdc={},{},{},{} f4={} msg={} "
        "bar={} count={} banner={} e0={} rank={} light={} altars={} rankLetter={} exp={} classes={} names={} "
        "results={} bf8={} clock={},{},{} tip={},{} sand={}",
        static_cast<int>(crywolf.state), static_cast<int>(crywolf.stage), std::bit_cast<std::uint32_t>(ui.float723a40),
        static_cast<int>(ui.byte723a3d), static_cast<int>(ui.byte723a44), LineOf(ui.contractLines[0]),
        LineOf(ui.contractLines[1]), static_cast<int>(ui.byte723ca0), static_cast<int>(ui.byte723bec), ui.dword723bd8,
        ui.dwords723bdc[0], ui.dwords723bdc[1], ui.dwords723bdc[2], ui.dwords723bdc[3], ui.dword7239f4,
        static_cast<int>(ui.message), ui.dword6c73d4, ui.dword6c73d8, ui.dword6c73dc, points, ui.dword6c73f8, ui.light,
        altars, static_cast<int>(ui.byte723bed), ui.dword723bf0, classes, names, static_cast<int>(ui.byte723bf9),
        static_cast<int>(ui.byte723bf8), ui.dword723bf4, ui.dword723bfc, ui.dword723c00,
        static_cast<int>(ui.tipTimerRestart), ui.tipTimerStart, static_cast<int>(crywolf.sandOverlay));
}

std::string ObjectText(const Events::EventsState& events)
{
    if (!events.eventObject)
        return std::format("object=- area={}", static_cast<int>(events.chaosCastleArea));
    const Events::EventMapObject& object = *events.eventObject;
    return std::format("object={},{},{},{},{},{},{},{} area={}", static_cast<int>(object.kind), object.field08,
                       object.field0c, static_cast<int>(object.field10), object.field14[0], object.field14[1],
                       object.field14[2], object.field14[3], static_cast<int>(events.chaosCastleArea));
}

std::string BattleText(const Kernel::GuildBattle& battle)
{
    const Kernel::GuildWarOutcomeState& outcome = battle.guildWarOutcome;
    return std::format("time={},{} outcome={},{},{},{},{}", static_cast<int>(battle.timeKind), battle.timeValue,
                       static_cast<int>(outcome.present), HexOf(outcome.firstName.data(), outcome.firstName.size()),
                       HexOf(outcome.secondName.data(), outcome.secondName.size()), outcome.firstScore,
                       outcome.secondScore);
}

std::string StateText(const Kernel::WorldState& world)
{
    const Kernel::MouseState& mouse = world.Mouse();
    return std::format("{} {} {} dialog={} click={},{}", CrywolfText(world.Crywolf()),
                       ObjectText(world.States().events), BattleText(world.GuildBattle()), world.Dialogs().current,
                       mouse.pendingClick ? 1 : 0, mouse.leftHeld ? 1 : 0);
}

// The part of the state a piece reads and writes: a recorded line holds only that.
std::string StateOf(const Kernel::WorldState& world, NoticePiece piece)
{
    switch (piece)
    {
    case NoticePiece::EventObject:
        return ObjectText(world.States().events);
    case NoticePiece::Time:
        return std::format("{} dialog={}", BattleText(world.GuildBattle()), world.Dialogs().current);
    case NoticePiece::Crywolf:
    case NoticePiece::Contract:
        break;
    }
    return CrywolfText(world.Crywolf());
}

struct FrameOfHud
{
    NoticePiece piece;
    bool seeded = false;
    Seams seams{};
    // The DC after the whole HUD and the event time.
    std::string end;
    HeldNoticeViews shown{};
};

// The texts of a view, noted as the game drew them: mode D, the font and the bytes.
void NoteTheTexts(TextTap& tap, const Events::NoticeViews& views)
{
    using Render::Text::FontKind;
    const auto note = [&tap](FontKind font, const std::string& text)
    { tap.Note('D', font, Core::EncodeWindows1252Xp(text).value_or(std::string())); };
    if (views.countdown != nullptr)
        note(FontKind::Normal, views.countdown->text);
    if (views.points != nullptr)
    {
        if (!views.points->points.empty())
            note(FontKind::Bold, views.points->points);
        note(FontKind::Bold, views.points->title);
        note(FontKind::BigBold, views.points->time);
    }
    if (views.time == nullptr)
        return;
    const Events::EventTimeView& time = *views.time;
    if (!time.time.empty())
    {
        note(FontKind::BigBold, time.time);
        note(FontKind::BigBold, time.time);
    }
    if (!time.outcomeShown)
        return;
    for (const std::string* text :
         {&time.title, &time.versus, &time.names[0], &time.names[1], &time.scores[0], &time.scores[1]})
        note(FontKind::BigBold, *text);
    for (const Events::VerdictView& line : time.verdict)
        note(FontKind::BigBold, line.text);
}

// Keeps the views of the piece under test.
void Hold(FrameOfHud& frame, Events::NoticeLayer layer, const Events::NoticeViews& views)
{
    const bool time = layer == Events::NoticeLayer::EventTime;
    if (frame.piece != (time ? NoticePiece::Time : NoticePiece::EventObject))
        return;
    frame.shown.layers.push_back(layer);
    if (views.countdown != nullptr)
        frame.shown.countdown = *views.countdown;
    if (views.points != nullptr)
        frame.shown.points = *views.points;
    if (views.time != nullptr)
        frame.shown.time = *views.time;
}

// The whole HUD and the event time on `canvas`, as the 2D pass runs them (0x637660 and 0x637668), cut at the piece's
// seams by ports of this frame's own.
void DrawTheFrame(Ui::GameHudContext& context, Kernel::WorldState& world, Canvas2d& canvas, FrameOfHud& frame)
{
    Kernel::HudState& hud = world.Hud();
    const auto enter = [&]
    {
        if (frame.seams.in)
            return;
        static_cast<void>(canvas.text.Take());
        if (frame.seeded)
            SeedTheBatch(canvas, hud);
        frame.seams.in = SeamOf(canvas, hud);
    };
    const auto leave = [&](std::optional<Seam>& into)
    {
        if (frame.seams.in && !into)
            into = SeamOf(canvas, hud);
    };

    Session::RuntimeStates& runtime = world.States();
    const SilencedPorts silenced(runtime);
    Events::NoticePorts noticePorts;
    noticePorts.show = [&](Events::NoticeLayer layer, const Events::NoticeViews& views)
    {
        Hold(frame, layer, views);
        NoteTheTexts(canvas.text, views);
    };
    runtime.events.noticePorts = &noticePorts;
    Hud::HeroNoticesPorts notices;
    notices.show = [&](Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView&)
    {
        if (frame.piece == NoticePiece::EventObject && layer == Hud::HeroNoticeLayer::Macro)
            enter();
    };
    runtime.chat.bubblePorts.show = [&](const Chat::BubblesView&)
    {
        if (frame.piece == NoticePiece::EventObject)
            leave(frame.seams.out);
    };
    Ui::SlidesPorts slides;
    slides.show = [](const Ui::SlidesView&) {};
    PersonalShop::ShopSignsPorts signs;
    signs.show = [](const PersonalShop::ShopSignsView&) {};
    // The next piece after stage 21 (the chat's input, the meters) and after stage 26 (the UI's 3D) ask their boxes
    // before they draw.
    const auto asked = [&]
    {
        if (frame.piece == NoticePiece::Crywolf || frame.piece == NoticePiece::Contract)
            leave(frame.seams.next);
    };
    Hud::BarPorts bar;
    bar.show = [&](Hud::BarLayer layer, const Hud::BarView&)
    {
        if (frame.piece == NoticePiece::Crywolf && layer == Hud::BarLayer::Fondo)
            enter();
        if (frame.piece == NoticePiece::Contract && layer == Hud::BarLayer::Medidores)
            enter();
    };
    bar.inZone = [&](std::string_view, int)
    {
        asked();
        return false;
    };
    bar.box = [&](std::string_view, int)
    {
        asked();
        return std::optional<Kernel::LayoutBox>();
    };
    Hud::ModuleStates states = Session::HudModuleStatesOf(world);
    states.heroNotices = &notices;
    states.slides = &slides;
    states.shopSigns = &signs;
    states.bar = &bar;
    // The pass's stages 0x637660 and 0x637668 draw on the HUD's canvas.
    const Ui::HudCanvasScope canvasScope(context, Render::Canvas::Hud);
    const auto done = Hud::DrawTheHud(context, states);
    EXPECT_TRUE(done.HasValue()) << (done.HasValue() ? "" : done.Error());
    if (frame.piece == NoticePiece::Time)
        enter();
    const auto time = Events::DrawTheEventTimeAndOutcome(context, runtime.events);
    EXPECT_TRUE(time.HasValue()) << (time.HasValue() ? "" : time.Error());
    if (frame.piece == NoticePiece::Time)
        leave(frame.seams.out);
    frame.end = DcOf(hud);
}
} // namespace

void NoticeScene::TheWorld()
{
    *m_data->text = TextsWith(*m_data, CrywolfTexts());
    m_savedCrywolf = m_world->Crywolf();
    m_savedHero = m_world->Hero();
    m_savedBattle = m_world->GuildBattle();
    m_savedHud = m_world->Hud();
    m_savedMouse = m_world->Mouse();
    m_savedUi = m_world->GameUi();
    m_savedClass = m_world->Hero().characterClass;
    m_savedLevel = m_world->OwnCharacter().level;
}

void NoticeScene::Clear(std::uint8_t map)
{
    Kernel::WorldState& world = *m_world;
    world.Panels() = Ui::PanelState{};
    world.Dialogs() = Ui::DialogState{};
    world.DialogBox() = Ui::DialogBoxState{};
    world.Mouse() = m_savedMouse;
    MoveTo(100.5f, 100.5f);
    // A hero left walking to an altar or sitting at it would send a C1 18, which no one does here.
    world.Hero() = m_savedHero;
    // Another map is loaded by the server's 1C; on the same one a 1C with gate 0 stands the hero back home.
    const bool loads = Maps::Number(world.CurrentMap()) != map;
    Teleport(map, T16::HomeX, T16::HomeY, loads ? std::uint8_t{1} : std::uint8_t{0});
    Run("cleared");
    // The packets' clock reads (the countdown's +0xc, Crywolf's 0x7239f4) are the same in any order of the states.
    m_clock.Advance(Core::Duration(std::chrono::seconds(1000)) - m_clock.Now());
    world.Crywolf() = m_savedCrywolf;
    world.GuildBattle() = m_savedBattle;
    world.Hud() = m_savedHud;
    world.Mouse() = m_savedMouse;
    world.GameUi() = m_savedUi;
    Events::EventsState& events = world.States().events;
    events.eventObject.reset();
    events.chaosCastleArea = Events::EventsState{}.chaosCastleArea;
    Session::ArmEventMapObject(world.CurrentMap(), world);
    TheHero(m_savedClass, m_savedLevel);
    world.Hero().pet.model = 0xffff;
    inputs = {};
}

void NoticeScene::TheHero(std::uint8_t characterClass, std::uint16_t level)
{
    m_world->Hero().characterClass = characterClass;
    m_world->OwnCharacter().characterClass = characterClass;
    m_world->OwnCharacter().level = level;
}

void NoticeScene::DrawCrywolf(int frames, std::uint32_t elapsed)
{
    Kernel::WorldState& world = *m_world;
    Canvas2d canvas;
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.texts = &*m_data->text;
    context.mouse = {-100, -100};
    context.tickCount = CountedFrom(world, NoticePiece::Crywolf) + elapsed;
    for (int frame = 0; frame < frames; ++frame)
    {
        canvas.sprites.Begin({1024, 768});
        const auto drawn = Events::Crywolf::DrawTheCrywolfInterface(context, world.States().events);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    }
}

void NoticeScene::ClickTheAltar(int altar)
{
    Kernel::ActorState target;
    target.type = static_cast<std::uint16_t>(0x204 + altar);
    target.key = static_cast<std::uint16_t>(0x13c + altar);
    const auto clicked =
        Events::Crywolf::ClickTheCrywolfAltar(*m_world, m_world->CurrentMap(), &*m_data->text, m_world->Hero(), target);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
}

void NoticeScene::PressTheContract(Ui::Point point)
{
    Kernel::WorldState& world = *m_world;
    world.Mouse().leftHeld = true;
    const auto stepped = Events::Crywolf::StepTheContractWindow({.world = world,
                                                                 .map = world.CurrentMap(),
                                                                 .texts = &*m_data->text,
                                                                 .events = &world.States().events,
                                                                 .heroPet = world.Hero().pet.model,
                                                                 .mouseX = point.x,
                                                                 .mouseY = point.y,
                                                                 .send = [](const Protocol::Outgoing&) {}});
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    world.Mouse().leftHeld = false;
}

namespace
{
std::string AfterOf(const Kernel::WorldState& world, const FrameOfHud& frame, const Seam& in, const Seam& out)
{
    return std::format("rand=+{} dc[{}] end[{}] {} texts[{}]", RandomsBetween(in.random, out.random), out.dc, frame.end,
                       StateOf(world, frame.piece), out.texts);
}

std::vector<DrawnVertex> Slice(const std::vector<DrawnVertex>& all, std::size_t from, std::size_t to)
{
    return {all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(to)};
}
} // namespace

void NoticeScene::RunTheHud(NoticePiece piece, Core::PixelSize screen, bool seeded, NoticeDrawn& drawn)
{
    Kernel::WorldState& world = *m_world;
    Canvas2d canvas;
    canvas.sprites.Begin(screen);
    canvas.sprites.SetBlend(Render::BlendMode::Opaque);
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.texts = &*m_data->text;
    context.items = &m_data->items->table;
    context.skills = &*m_data->skills;
    context.chosenServer = std::uint16_t{0};
    context.mouse = inputs.mouse;
    context.worldClock = inputs.worldClock;
    context.tickCount = CountedFrom(world, piece) + inputs.elapsed;
    FrameOfHud frame{.piece = piece, .seeded = seeded, .seams = {}, .end = {}};
    DrawTheFrame(context, world, canvas, frame);
    const bool crywolfs = piece == NoticePiece::Crywolf || piece == NoticePiece::Contract;
    const std::optional<Seam>& out = crywolfs ? frame.seams.next : frame.seams.out;
    if (!frame.seams.in || !out)
    {
        ADD_FAILURE() << "the HUD never got to the piece's seams";
        return;
    }
    drawn.in = frame.seams.in->handOff;
    drawn.out = out->handOff;
    if (crywolfs)
        drawn.next = out->handOff;
    drawn.seededOut = out->handOff;
    drawn.seededDc = out->dc;
    drawn.vertices = Slice(canvas.Vertices(), frame.seams.in->at, out->at);
    drawn.after = AfterOf(world, frame, *frame.seams.in, *out);
    drawn.shown = frame.shown;
}

NoticeDrawn NoticeScene::DrawThePiece(NoticePiece piece, Core::PixelSize screen)
{
    Kernel::WorldState& world = *m_world;
    const bool crywolfs = piece == NoticePiece::Crywolf || piece == NoticePiece::Contract;
    // From the same world each time: the frame as it is for the batch the piece gets, Crywolf's own functions for what
    // they leave of it (the pieces after them change it before any port is asked), the frame with a batch unlike any of
    // the game's, and last the frame whose leftovers stay.
    NoticeDrawn alone;
    BatchHandOff seededOut{};
    std::string seededDc;
    {
        NoticeDrawn first;
        {
            const Rewound rewound(world);
            RunTheHud(piece, screen, false, first);
        }
        if (crywolfs)
        {
            alone = DrawAlone(piece, screen, first.in, false);
            const NoticeDrawn seeded = DrawAlone(piece, screen, first.in, true);
            seededOut = seeded.out;
            seededDc = seeded.seededDc;
        }
        else
        {
            const Rewound rewound(world);
            NoticeDrawn seeded;
            RunTheHud(piece, screen, true, seeded);
            seededOut = seeded.seededOut;
            seededDc = seeded.seededDc;
        }
    }
    NoticeDrawn drawn;
    RunTheHud(piece, screen, false, drawn);
    drawn.seededOut = seededOut;
    drawn.seededDc = seededDc;
    if (crywolfs)
        drawn.out = alone.out;
    return drawn;
}

NoticeDrawn NoticeScene::DrawAlone(NoticePiece piece, Core::PixelSize screen, const BatchHandOff& in, bool seeded)
{
    Kernel::WorldState& world = *m_world;
    const Rewound rewound(world);
    Canvas2d canvas;
    canvas.sprites.Begin(screen);
    canvas.sprites.SetBlend(in.blend);
    canvas.sprites.SetColor(in.color);
    Ui::GameHudContext context = HudContextOf(world, canvas.random, canvas.sound, canvas.sprites, canvas.text);
    context.paint = {.color = in.color, .blend = in.blend};
    context.texts = &*m_data->text;
    context.mouse = inputs.mouse;
    context.worldClock = inputs.worldClock;
    context.tickCount = CountedFrom(world, piece) + inputs.elapsed;
    if (seeded)
        SeedTheBatch(canvas, world.Hud());
    const Ui::HudCanvasScope canvasScope(context, Render::Canvas::Hud);
    const auto done = piece == NoticePiece::Crywolf
                          ? Events::Crywolf::DrawTheCrywolfInterface(context, world.States().events)
                          : Events::Crywolf::DrawTheCrywolfContract(context, world.States().events);
    EXPECT_TRUE(done.HasValue()) << (done.HasValue() ? "" : done.Error());
    NoticeDrawn drawn;
    drawn.in = in;
    drawn.out = HandOffOf(canvas.sprites);
    drawn.seededDc = DcOf(world.Hud());
    drawn.vertices = canvas.Vertices();
    return drawn;
}

void NoticeScene::StepTheDialog(int x, int y)
{
    Kernel::WorldState& world = *m_world;
    world.Mouse().pendingClick = true;
    Crt::CrtRandom random{Seed};
    const Ui::GameUiContext context{.world = world, .random = random, .input = m_input, .mouseX = x, .mouseY = y};
    const auto stepped = Hud::StepTheGameDialogs(context, Session::HudModuleStatesOf(world));
    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
}

std::string NoticeProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    return std::format("open={:08x} {} {}", scene.OpenPanels(), StateText(world), DcOf(world.Hud()));
}
} // namespace Client::Tests
