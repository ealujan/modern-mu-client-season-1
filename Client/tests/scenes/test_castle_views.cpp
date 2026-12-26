#include "CastleSiege/CastleWindowDrawing.h"
#include "CastleSiege/CastleWindows.h"
#include "support/EventMaps.h"
#include "support/RecordingTextDrawer.h"
#include "Render/Text/FontSet.h"

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Windows1252.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextCache.h"
#include "Session/RuntimeStates.h"
#include "Tables/TextTable.h"
#include "Ui/Widget.h"
#include "Ui/GameHudContext.h"
#include "Ui/GridCells.h"
#include "Ui/ItemMarks.h"
#include "support/CastleScenes.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <array>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

// The registration, hunting ground and Senior windows as views (events Tasks 7 and 8): what their fills read and write
// of the game. The ported drawing from those views is pinned by the recordings of data/castle/
// (test_castle_scenes.cpp).
namespace
{
using Client::CastleSiege::CastleButtonId;
using Client::CastleSiege::CastleHuntView;
using Client::CastleSiege::CastleRegistrationView;
using Client::CastleSiege::CastleSeniorView;
using Client::Render::Text::FontKind;
using Client::Tests::CastleScene;
using Client::Tests::CastleState;

constexpr std::uint32_t Seed = 0x5eed0ca5u;

// What one fill runs on: its rand() and its 2D, which it must leave empty.
struct FillFrame
{
    explicit FillFrame(Client::Kernel::WorldState& world, const Client::Tables::TextTable& texts)
        : context(Client::Tests::HudContextOf(world, random, sound, sprites, drawer))
    {
        sprites.Begin({1024, 768});
        context.texts = &texts;
    }

    Client::Crt::CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    Client::Render::SpriteBatch sprites;
    Client::Tests::FakeGlyphRasterizer letters;
    Client::Tests::FakeTextureStore store;
    Client::Render::Text::TextCache cache{letters, store};
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    Client::Render::Frame::TextCacheDrawer drawer{cache, sprites, log};
    Client::Ui::GameHudContext context;
};

class CastleViewsTest : public CastleScene
{
protected:
    void Open(std::string_view name)
    {
        for (const CastleState& state : Client::Tests::CastleStates())
        {
            if (state.name == name)
            {
                state.open(*this);
                return;
            }
        }
        ADD_FAILURE() << "no state " << name;
    }

    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return MutableWorld().States().castleSiege;
    }

    CastleRegistrationView Registration(FillFrame& frame)
    {
        CastleRegistrationView view;
        const auto filled =
            Client::CastleSiege::CastleDraw::FillTheRegistration(frame.context, Castle().registration, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        EXPECT_TRUE(frame.sprites.Vertices().empty());
        return view;
    }

    CastleRegistrationView Registration()
    {
        FillFrame frame(MutableWorld(), *m_data->text);
        return Registration(frame);
    }

    CastleHuntView Hunt()
    {
        FillFrame frame(MutableWorld(), *m_data->text);
        CastleHuntView view;
        const auto filled = Client::CastleSiege::CastleDraw::FillTheHunt(frame.context, Castle().huntZone, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        EXPECT_TRUE(frame.sprites.Vertices().empty());
        return view;
    }

    CastleSeniorView Senior(FillFrame& frame, Client::Ui::Point mouse = {})
    {
        frame.context.mouse = mouse;
        CastleSeniorView view;
        const auto filled = Client::CastleSiege::CastleDraw::FillTheSenior(
            frame.context, Castle().senior, Castle().data, MutableWorld().Panels().delegated.castleSiegeListMode, view);
        EXPECT_TRUE(filled.HasValue()) << filled.Error();
        EXPECT_TRUE(frame.sprites.Vertices().empty());
        return view;
    }

    CastleSeniorView Senior(std::string_view state, Client::Ui::Point mouse = {})
    {
        Clear();
        Open(state);
        FillFrame frame(MutableWorld(), *m_data->text);
        return Senior(frame, mouse);
    }
};

std::vector<std::string> Slots(const std::vector<Client::CastleSiege::CastleTextView>& lines)
{
    std::vector<std::string> slots;
    for (const Client::CastleSiege::CastleTextView& line : lines)
        slots.push_back(line.slot);
    return slots;
}

using Words = std::vector<std::string>;

Words Kinds(const std::vector<Client::CastleSiege::CastleTextView>& lines)
{
    Words kinds;
    for (const Client::CastleSiege::CastleTextView& line : lines)
        kinds.push_back(line.kind);
    return kinds;
}

struct PageLooks
{
    std::string_view state;
    std::string_view page;
    Words slots;
    Words kinds;
    // The font of the shown button's label, B or N; empty without one.
    std::string_view button{};
};

std::string_view ButtonFont(const Client::CastleSiege::CastleButtonView& button)
{
    if (!button.shown)
        return "";
    return button.font == FontKind::Bold ? "B" : "N";
}

std::vector<PageLooks> RegistrationPages()
{
    const Words state{"inicio", "fin", "estado", "proximo", "proximo-fecha", "restante"};
    const Words normal(state.size(), "normal");
    const Words notice{"aviso"};
    const Words plain{"normal"};
    const Words bold{"titulo"};
    const Words headers(4, "cabecera");
    const Words registeredHeaders(3, "cabecera");
    return {{"registro-1-estado", "estado", state, normal},
            {"registro-8-estado", "estado", {"inicio", "fin", "estado"}, Words(3, "normal")},
            {"registro-1-registrar", "inscripcion", {}, {}, "N"},
            {"registro-1-no-maestro", "aviso", notice, plain},
            {"registro-1-ya-registrado", "aviso", notice, plain},
            {"registro-3-1-marcas", "marcas", {"marcas", "propias", "inscriptas"}, Words(3, "normal"), "N"},
            {"registro-3-registrar", "aviso", notice, plain},
            {"registro--1-registrar", "aviso", notice, plain},
            {"registro-2-registrar", "aviso", notice, plain},
            {"registro-4-registrar", "aviso", {"aviso", "aviso-2"}, {"titulo", "titulo"}},
            {"registro-5-registrar", "aviso", notice, plain},
            {"registro-6-registrar", "aviso", notice, plain},
            {"registro-7-registrar", "aviso", notice, plain},
            {"registro-8-registrar", "aviso", notice, bold},
            {"registro-9-registrar", "aviso", notice, plain},
            {"registro-1-lista-3", "lista", headers, Words(4, "titulo"), "N"},
            {"registro-5-lista-3", "lista", registeredHeaders, Words(3, "titulo"), "N"},
            {"registro-2-lista", "lista", {}, {}, "B"},
            {"registro-8-lista", "lista", notice, bold, "B"}};
}

TEST_F(CastleViewsTest, TheRegistrationViewIsEachStatesPage)
{
    Open("registro-1-estado");
    CastleRegistrationView view = Registration();
    EXPECT_EQ(view.page, "estado");
    EXPECT_EQ(Slots(view.lines), (Words{"inicio", "fin", "estado", "proximo", "proximo-fecha", "restante"}));
    EXPECT_EQ(view.tabs[0].kind, "elegida");
    EXPECT_EQ(view.tabs[1].kind, "normal");
    EXPECT_FALSE(view.button.shown);
    EXPECT_TRUE(view.title.boxed);
    EXPECT_FALSE(view.list.has_value());

    Open("registro-1-registrar");
    view = Registration();
    EXPECT_EQ(view.page, "inscripcion");
    EXPECT_TRUE(view.button.shown);
    EXPECT_EQ(view.button.id, CastleButtonId::Register);

    Open("registro-3-1-marcas");
    view = Registration();
    EXPECT_EQ(view.page, "marcas");
    EXPECT_EQ(Slots(view.lines), (Words{"marcas", "propias", "inscriptas"}));

    Open("registro-2-registrar");
    view = Registration();
    EXPECT_EQ(view.page, "aviso");
    EXPECT_EQ(Slots(view.lines), (Words{"aviso"}));
    EXPECT_FALSE(view.button.shown);

    Open("registro-5-lista-3");
    view = Registration();
    EXPECT_EQ(view.page, "lista");
    EXPECT_TRUE(view.registeredList);
    EXPECT_TRUE(view.list.has_value());
    EXPECT_EQ(view.lines.size(), 3u);
    ASSERT_EQ(view.rows.size(), 3u);
    EXPECT_EQ(view.rows[0].columns.size(), 2u);
}

TEST_F(CastleViewsTest, TheMarksAreCountedOncePerDraw)
{
    Open("registro-3-200-marcas");
    FillFrame frame(MutableWorld(), *m_data->text);
    Client::Crt::CrtRandom once{Seed};
    std::uint8_t depth = frame.context.ownRecordDepth;
    static_cast<void>(Client::CastleSiege::CastleUi::CountMarks(MutableWorld(), once, depth));
    ASSERT_NE(once.State(), Seed);
    static_cast<void>(Registration(frame));
    EXPECT_EQ(frame.random.State(), once.State());
}

TEST_F(CastleViewsTest, TheGuildListSkipsTheOthersUntilStateFour)
{
    // Every third of the forty is the hero's.
    Open("registro-1-lista-40");
    CastleRegistrationView view = Registration();
    EXPECT_FALSE(view.registeredList);
    ASSERT_FALSE(view.rows.empty());
    for (const Client::CastleSiege::CastleGuildRowView& row : view.rows)
    {
        EXPECT_EQ(row.name, "Talas");
        EXPECT_EQ(row.columns.size(), 3u);
    }
    // From state 4 every guild's row shows: the siege's list, filled on its own (no page shows it there).
    Castle().registration.state = 4;
    FillFrame frame(MutableWorld(), *m_data->text);
    CastleRegistrationView every;
    const auto filled =
        Client::CastleSiege::CastleDraw::FillTheGuildList(frame.context, Castle().registration, false, every);
    ASSERT_TRUE(filled.HasValue()) << filled.Error();
    ASSERT_EQ(every.rows.size(), 18u);
    EXPECT_NE(every.rows[1].name, "Talas");
}

// 0x46fe00: the headers stand 12 units above the list's box, the rows inside it, wherever the zone puts it.
TEST_F(CastleViewsTest, AMovedListTakesItsHeadersAndRowsWithIt)
{
    for (const std::string_view state : {"registro-1-lista-3", "registro-5-lista-3"})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        const CastleRegistrationView before = Registration();
        const Client::CastleSiege::CastlePorts ports{
            .place = [](auto /*layer*/, const auto& /*views*/) {},
            .zone = [](auto /*layer*/, std::string_view zone, int /*index*/) -> std::optional<Client::Ui::Rect>
            {
                if (zone != "lista")
                    return std::nullopt;
                return Client::Ui::Rect{450, 155, 157, 235};
            },
            .show = nullptr};
        FillFrame frame(MutableWorld(), *m_data->text);
        CastleRegistrationView moved;
        const auto filled =
            Client::CastleSiege::CastleDraw::FillTheRegistration(frame.context, Castle().registration, moved, &ports);
        ASSERT_TRUE(filled.HasValue()) << filled.Error();
        ASSERT_EQ(moved.lines.size(), before.lines.size());
        for (std::size_t i = 0; i < moved.lines.size(); ++i)
        {
            EXPECT_EQ(moved.lines[i].top, 143);
            EXPECT_EQ(moved.lines[i].left, before.lines[i].left - 20);
        }
        ASSERT_FALSE(moved.rows.empty());
        ASSERT_EQ(moved.rows.size(), before.rows.size());
        EXPECT_EQ(moved.rows[0].top, before.rows[0].top + 30);
    }
}

// A skin with a zone changed for one without it: the original's boxes come back, not the last skin's.
TEST_F(CastleViewsTest, ADocumentWithoutAZoneKeepsTheOriginalsBox)
{
    const auto everyZone = [](auto /*layer*/, std::string_view /*zone*/, int /*index*/)
    { return std::optional<Client::Ui::Rect>(Client::Ui::Rect{300, 200, 90, 40}); };
    const auto noZone = [](auto /*layer*/, std::string_view /*zone*/, int /*index*/)
    { return std::optional<Client::Ui::Rect>(); };
    Open("registro-5-lista-3");
    for (const bool moved : {true, false})
    {
        SCOPED_TRACE(moved ? "moved" : "without zones");
        Client::CastleSiege::CastlePorts ports{
            .place = [](auto /*layer*/, const auto& /*views*/) {}, .zone = noZone, .show = nullptr};
        if (moved)
            ports.zone = everyZone;
        FillFrame frame(MutableWorld(), *m_data->text);
        CastleRegistrationView view;
        const auto filled =
            Client::CastleSiege::CastleDraw::FillTheRegistration(frame.context, Castle().registration, view, &ports);
        ASSERT_TRUE(filled.HasValue()) << filled.Error();
    }
    const auto& list = Castle().registration.registeredGuildList.base;
    EXPECT_EQ((std::array{list.x, list.y, list.width, list.height}), (std::array{470, 360, 157, 235}));
    const auto& button = Castle().registration.button.base;
    EXPECT_EQ((std::array{button.x, button.y, button.width, button.height}), (std::array{520, 367, 50, 18}));
}

TEST_F(CastleViewsTest, TheHuntViewIsEachMode)
{
    Open("caza-1-con-zen");
    CastleHuntView view = Hunt();
    EXPECT_EQ(view.mode, "visitante");
    EXPECT_EQ(view.lines.front().kind, "alcanza");
    EXPECT_TRUE(view.buttons[3].shown);
    EXPECT_FALSE(view.buttons[0].shown);

    Open("caza-1-sin-zen");
    EXPECT_EQ(Hunt().lines.front().kind, "no-alcanza");

    Open("caza-1-cerrada");
    view = Hunt();
    EXPECT_EQ(view.mode, "cerrada");
    EXPECT_EQ(view.lines.size(), 4u);
    EXPECT_EQ(view.buttons[3].look.kind, "deshabilitado");

    Open("caza-2");
    view = Hunt();
    EXPECT_EQ(view.mode, "simple");
    EXPECT_EQ(view.lines.size(), 1u);

    Open("caza-3");
    view = Hunt();
    EXPECT_EQ(view.mode, "administrador");
    EXPECT_TRUE(view.allowed);
    EXPECT_FALSE(view.fee.empty());
    EXPECT_FALSE(view.edited.empty());
    EXPECT_FALSE(view.unit.empty());
    for (const Client::CastleSiege::CastleButtonView& button : view.buttons)
        EXPECT_TRUE(button.shown);
}

TEST_F(CastleViewsTest, TheVisitorsButtonGoesBackToFreeAfterTheFill)
{
    Open("caza-1-cerrada");
    const CastleHuntView view = Hunt();
    EXPECT_EQ(view.buttons[3].look.kind, "deshabilitado");
    EXPECT_EQ(Castle().huntZone.enter.base.state, 0);
}

TEST_F(CastleViewsTest, TheFillWritesTheButtonsPlaces)
{
    Open("registro-1-registrar");
    Castle().registration.button.base.x = 0;
    Castle().registration.button.base.y = 0;
    const CastleRegistrationView registration = Registration();
    EXPECT_EQ(Castle().registration.x, 450);
    EXPECT_EQ(Castle().registration.button.base.x, 520);
    EXPECT_EQ(Castle().registration.button.base.y, 115);
    EXPECT_EQ(registration.button.look.left, 520);
    EXPECT_EQ(registration.button.look.top, 115);

    Open("caza-3");
    Castle().huntZone.commit.base.y = 0;
    Castle().huntZone.plus.base.y = 0;
    Castle().huntZone.minus.base.y = 0;
    Castle().huntZone.enter.base.y = 0;
    static_cast<void>(Hunt());
    EXPECT_EQ(Castle().huntZone.commit.base.y, 228);
    EXPECT_EQ(Castle().huntZone.plus.base.y, 183);
    EXPECT_EQ(Castle().huntZone.minus.base.y, 203);
    EXPECT_EQ(Castle().huntZone.enter.base.y, 329);
}

// What a document will bind (events Task 7's review, I1).
TEST_F(CastleViewsTest, EachPageHasItsSlotsAndKinds)
{
    for (const PageLooks& looks : RegistrationPages())
    {
        SCOPED_TRACE(looks.state);
        Clear();
        Open(looks.state);
        const CastleRegistrationView view = Registration();
        EXPECT_EQ(view.page, looks.page);
        EXPECT_EQ(Slots(view.lines), looks.slots);
        EXPECT_EQ(Kinds(view.lines), looks.kinds);
        EXPECT_EQ(ButtonFont(view.button), looks.button);
    }
}

TEST_F(CastleViewsTest, EachHuntModeHasItsSlotsKindsAndButtons)
{
    const std::vector<PageLooks> modes{
        {"caza-3",
         "administrador",
         {"cabeza", "nota-1", "nota-2", "nota-3", "casilla", "precio", "maximo", "paso-titulo", "paso"},
         {"titulo", "normal", "normal", "normal", "normal", "titulo", "normal", "normal", "normal"},
         "N"},
        {"caza-1-con-zen", "visitante", {"precio", "entrada-1", "entrada-2"}, {"alcanza", "titulo", "titulo"}, "B"},
        {"caza-1-sin-zen", "visitante", {"precio", "entrada-1", "entrada-2"}, {"no-alcanza", "titulo", "titulo"}, "B"},
        {"caza-1-cerrada", "cerrada", {"cerrada-1", "cerrada-2", "cerrada-3", "cerrada-4"}, Words(4, "titulo"), "B"},
        {"caza-2", "simple", {"entrada-1"}, {"titulo"}, "B"}};
    for (const PageLooks& looks : modes)
    {
        SCOPED_TRACE(looks.state);
        Clear();
        Open(looks.state);
        const CastleHuntView view = Hunt();
        EXPECT_EQ(view.mode, looks.page);
        EXPECT_EQ(Slots(view.lines), looks.slots);
        EXPECT_EQ(Kinds(view.lines), looks.kinds);
        EXPECT_EQ(view.buttons[3].id, CastleButtonId::HuntEnter);
        EXPECT_EQ(ButtonFont(view.buttons[3]), looks.button);
        if (view.mode != "administrador")
            continue;
        EXPECT_EQ(view.buttons[0].id, CastleButtonId::HuntCommit);
        EXPECT_EQ(view.buttons[1].id, CastleButtonId::HuntPlus);
        EXPECT_EQ(view.buttons[2].id, CastleButtonId::HuntMinus);
        EXPECT_EQ(ButtonFont(view.buttons[0]), "N");
    }
}

// The font of each text of Senior's window, B or N in the order drawn: the fake letters cannot tell them apart. The
// other two windows' are their documents' (test_season1_castle).
TEST_F(CastleViewsTest, EachTextOfTheWindowsHasItsFont)
{
    const std::vector<std::pair<std::string_view, std::string>> fonts{
        {"senior-puerta-1", "BBBBBBNNNNNBNN"},     {"senior-puerta-1-muerta", "BBBBBBN"},
        {"senior-estatua-1", "BBBBBBNNNNNNNBNNN"}, {"senior-impuestos-1", "BBBBBBNNNNNNBBBBBBBNBBB"},
        {"senior-mezcla", "BBBBBNNNBBBBBBB"},      {"senior-mezcla-sin-maestro", "BBBBBB"}};
    for (const auto& [state, expected] : fonts)
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        FillFrame frame(MutableWorld(), *m_data->text);
        Client::Tests::RecordingTextDrawer drawn{frame.sprites};
        Client::Ui::GameHudContext context =
            Client::Tests::HudContextOf(MutableWorld(), frame.random, frame.sound, frame.sprites, drawn);
        context.texts = &*m_data->text;
        const auto done = Client::CastleSiege::DrawTheCastleWindows(context, Castle());
        ASSERT_TRUE(done.HasValue()) << done.Error();
        std::string read;
        for (const Client::Tests::RecordedText& text : drawn.texts)
        {
            const bool bold = text.style.font == FontKind::Bold;
            read += bold ? 'B' : text.style.font == FontKind::Normal ? 'N' : '?';
        }
        EXPECT_EQ(read, expected);
    }
}

TEST_F(CastleViewsTest, TheGuildNamesComeInUtf8)
{
    Open("registro-5-lista-3");
    Packet(Client::Tests::Packets::RegisteredGuildList(
        1, std::array{Client::Tests::Packets::RegisteredGuildFields{.first = 1,
                                                                    .name = "\xd1"
                                                                            "and\xfa"}}));
    const CastleRegistrationView view = Registration();
    ASSERT_EQ(view.rows.size(), 1u);
    EXPECT_EQ(view.rows[0].name, "\xc3\x91"
                                 "and\xc3\xba");
}

// The rows start at the first one in view; the list keeps the last guild sent first.
TEST_F(CastleViewsTest, TheListSaysWhichRowItShowsFirst)
{
    std::vector<std::int32_t> shown;
    for (const std::string_view state : {"registro-5-lista-40", "registro-5-lista-40-rueda"})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        const CastleRegistrationView view = Registration();
        ASSERT_TRUE(view.list.has_value());
        ASSERT_FALSE(view.rows.empty());
        const std::int32_t first = view.list->firstShown;
        const std::int32_t sent = 39 - first;
        EXPECT_EQ(view.rows[0].name, sent % 3 == 0 ? std::string("Talas") : std::format("Gremio{:02}", sent));
        shown.push_back(first);
    }
    EXPECT_NE(shown.front(), shown.back());
}

// Each NPC's bars: the life level's width (6 a level and 6), the life's part of it, and the two levels' widths.
TEST_F(CastleViewsTest, EachNpcsBarsAreTheirExactWidths)
{
    const CastleSeniorView gates = Senior("senior-puerta-1");
    ASSERT_EQ(gates.npcs.size(), 6u);
    // CastleNpcs: life level i % 4, defense (i + 1) % 4 and (i + 1) / 7 of its life.
    constexpr std::array<float, 6> GateFull{6, 12, 18, 24, 6, 12};
    constexpr std::array<std::int32_t, 6> GateMaximum{500000, 800000, 1500000, 3000000, 500000, 800000};
    constexpr std::array<float, 6> GateDefense{12, 18, 24, 6, 12, 18};
    for (std::size_t i = 0; i < gates.npcs.size(); ++i)
    {
        SCOPED_TRACE(i);
        const Client::CastleSiege::CastleNpcView& npc = gates.npcs[i];
        EXPECT_TRUE(npc.shown);
        EXPECT_TRUE(npc.alive);
        EXPECT_FALSE(npc.statue);
        EXPECT_EQ(npc.chosen, i == 0);
        EXPECT_EQ(npc.full, GateFull[i]);
        const std::int32_t life = GateMaximum[i] / 7 * static_cast<std::int32_t>(i + 1);
        EXPECT_EQ(npc.life, Client::CastleSiege::NpcLifeBarWidth(life, GateMaximum[i], GateFull[i]));
        EXPECT_EQ(npc.defense, GateDefense[i]);
        EXPECT_EQ(npc.recovery, 0.0f);
    }
    const CastleSeniorView statues = Senior("senior-estatua-2");
    ASSERT_EQ(statues.npcs.size(), 4u);
    constexpr std::array<std::int32_t, 4> StatueMaximum{400000, 750000, 1300000, 2500000};
    constexpr std::array<float, 4> Levels{12, 18, 24, 6};
    for (std::size_t i = 0; i < statues.npcs.size(); ++i)
    {
        SCOPED_TRACE(i);
        const Client::CastleSiege::CastleNpcView& npc = statues.npcs[i];
        EXPECT_TRUE(npc.statue);
        EXPECT_EQ(npc.chosen, i == 1);
        const float full = 6.0f * static_cast<float>(i + 1);
        EXPECT_EQ(npc.full, full);
        const std::int32_t life = StatueMaximum[i] / 5 * static_cast<std::int32_t>(i + 1);
        EXPECT_EQ(npc.life, Client::CastleSiege::NpcLifeBarWidth(life, StatueMaximum[i], full));
        EXPECT_EQ(npc.defense, Levels[i]);
        EXPECT_EQ(npc.recovery, Levels[i]);
    }
}

TEST_F(CastleViewsTest, ADeadGateShowsOnlyItsBuyButton)
{
    const CastleSeniorView view = Senior("senior-puerta-1-muerta");
    ASSERT_EQ(view.npcs.size(), 6u);
    EXPECT_TRUE(view.npcs[0].shown);
    EXPECT_FALSE(view.npcs[0].alive);
    EXPECT_TRUE(view.npcs[0].chosen);
    EXPECT_EQ(view.npcs[0].full, 0.0f);
    EXPECT_EQ(view.npcs[0].life, 0.0f);
    EXPECT_EQ(Slots(view.lines), (Words{"titulo"}));
    EXPECT_TRUE(view.buttons[0].shown);
    EXPECT_EQ(view.buttons[0].id, CastleButtonId::NpcAct);
    EXPECT_EQ(view.buttons[0].font, FontKind::Normal);
    EXPECT_EQ(view.buttons[0].look.top, 253);
    for (std::size_t button = 1; button < view.buttons.size(); ++button)
        EXPECT_FALSE(view.buttons[button].shown) << button;
}

// 0x668230: the chaos tax's up arrow is at (607, 87).
TEST_F(CastleViewsTest, ATaxArrowChangesTheTaxAndSpendsTheReleaseInTheFill)
{
    Clear();
    Open("senior-impuestos-1");
    Castle().data.SetU32(Client::CastleSiege::ChaosTaxAt, 2);
    MutableWorld().Mouse().pendingClick = true;
    MutableWorld().Mouse().releasedClick = false;
    FillFrame held(MutableWorld(), *m_data->text);
    CastleSeniorView view = Senior(held, {608, 88});
    EXPECT_EQ(view.arrows, (std::array<std::string, 4>{"apretada", "normal", "normal", "normal"}));
    EXPECT_EQ(Castle().data.U32(Client::CastleSiege::ChaosTaxAt), 2u);

    MutableWorld().Mouse().releasedClick = true;
    FillFrame released(MutableWorld(), *m_data->text);
    view = Senior(released, {608, 88});
    EXPECT_EQ(Castle().data.U32(Client::CastleSiege::ChaosTaxAt), 3u);
    EXPECT_FALSE(MutableWorld().Mouse().releasedClick);
    // The line after the arrows reads the tax they left.
    ASSERT_GT(view.lines.size(), 1u);
    EXPECT_EQ(view.lines[1].slot, "impuesto-caos");
    EXPECT_NE(view.lines[1].text.text.find('3'), std::string::npos) << view.lines[1].text.text;
    EXPECT_EQ(released.random.State(), Seed);
}

// The chaos tax's two arrows share the row y = 99: one release there moves only the first.
TEST_F(CastleViewsTest, OneReleaseMovesOneArrow)
{
    Clear();
    Open("senior-impuestos-1");
    MutableWorld().Mouse().pendingClick = true;
    MutableWorld().Mouse().releasedClick = true;
    FillFrame frame(MutableWorld(), *m_data->text);
    const CastleSeniorView view = Senior(frame, {610, 99});
    EXPECT_EQ(view.arrows, (std::array<std::string, 4>{"apretada", "apretada", "normal", "normal"}));
    EXPECT_EQ(Castle().data.U32(Client::CastleSiege::ChaosTaxAt), 2u);
    EXPECT_EQ(Castle().data.U32(Client::CastleSiege::StoreTaxAt), 1u);
}

TEST_F(CastleViewsTest, TheCraftPageReadsTheGridOfTheChaosBox)
{
    CastleSeniorView view = Senior("a-mano-senior-mezcla-con-items");
    EXPECT_EQ(view.x, 257);
    EXPECT_EQ(view.page, "mezcla");
    ASSERT_EQ(view.cells.size(), 32u);
    // Items in cells 0 (no warning) and 9 (the mouse's).
    using Client::Ui::GridCell;
    using Client::Ui::ItemMark;
    std::vector<GridCell> expected(32);
    expected[0] = {.filled = true, .mark = ItemMark::Normal};
    expected[9] = {.filled = true, .mark = ItemMark::Over};
    EXPECT_EQ(view.cells, expected);

    // Each warning's tint, and one without a kind keeps the previous cell's.
    auto& grid = MutableWorld().NpcGrids().chaosBox;
    grid[0].warning = 1;
    grid[1].warning = 3;
    grid[2].warning = 2;
    grid[9].warning = 200;
    grid[10].warning = 200;
    grid[10].id = 0x1c15;
    grid[8].warning = 4;
    for (std::size_t worn = 0; worn < 4; ++worn)
        grid[24 + worn].warning = static_cast<std::uint8_t>(5 + worn);
    FillFrame frame(MutableWorld(), *m_data->text);
    view = Senior(frame);
    ASSERT_EQ(view.cells.size(), 32u);
    const auto cell = [](bool filled, ItemMark mark) { return GridCell{.filled = filled, .mark = mark}; };
    EXPECT_EQ(view.cells[0], cell(true, ItemMark::Grey));
    EXPECT_EQ(view.cells[1], cell(false, ItemMark::Refused));
    EXPECT_EQ(view.cells[2], cell(false, ItemMark::Over));
    EXPECT_EQ(view.cells[8], cell(false, ItemMark::Jewel));
    EXPECT_EQ(view.cells[9], cell(true, ItemMark::Jewel));
    EXPECT_EQ(view.cells[10], cell(true, ItemMark::Jewel));
    EXPECT_EQ(view.cells[11], cell(false, ItemMark::Normal));
    EXPECT_EQ(view.cells[24], cell(false, ItemMark::Worn));
    EXPECT_EQ(view.cells[25], cell(false, ItemMark::VeryWorn));
    EXPECT_EQ(view.cells[26], cell(false, ItemMark::NearlyBroken));
    EXPECT_EQ(view.cells[27], cell(false, ItemMark::Broken));
}

TEST_F(CastleViewsTest, TheFourthTabsHeightFollowsTheThird)
{
    EXPECT_FALSE(Senior("senior-puerta-1").fourthTabTall);
    EXPECT_TRUE(Senior("senior-impuestos-1").fourthTabTall);
    EXPECT_FALSE(Senior("senior-mezcla").fourthTabTall);
}

struct SeniorPage
{
    std::string_view state;
    std::string_view page;
    std::int32_t x = 450;
    Words tabs;
    Words slots;
    Words kinds;
    // left - x and top of each line.
    std::vector<std::pair<std::int32_t, std::int32_t>> places;
    std::array<bool, 7> buttons{};
};

std::vector<SeniorPage> SeniorPages()
{
    const Words open{"elegida", "normal", "normal", "normal"};
    return {{"senior-puerta-1",
             "puertas",
             450,
             open,
             {"titulo", "vida", "defensa", "mejora", "mejora-vida", "mejora-defensa"},
             {"titulo", "normal", "normal", "titulo", "normal", "normal"},
             {{0, 71}, {0, 253}, {0, 267}, {0, 324}, {30, 348}, {30, 366}},
             {true, true, true}},
            {"senior-estatua-1",
             "estatuas",
             450,
             {"normal", "elegida", "normal", "normal"},
             {"titulo", "vida", "defensa", "recuperacion", "mejora", "mejora-vida", "mejora-defensa",
              "mejora-recuperacion"},
             {"titulo", "normal", "normal", "normal", "titulo", "normal", "normal", "normal"},
             {{0, 71}, {0, 253}, {0, 267}, {0, 281}, {0, 332}, {30, 349}, {30, 366}, {30, 383}},
             {true, true, true, true}},
            {"senior-impuestos-1",
             "impuestos",
             450,
             {"normal", "normal", "elegida", "normal"},
             {"titulo", "impuesto-caos", "impuesto-tienda", "nota-1", "nota-2", "nota-3", "explicacion-1",
              "explicacion-2", "explicacion-3", "explicacion-4", "explicacion-5", "explicacion-6", "dinero", "retiro-1",
              "retiro-2", "retiro-3"},
             {"titulo", "normal", "normal", "normal", "normal", "normal", "rosa", "rosa", "rosa", "rosa", "rosa",
              "rosa", "titulo", "rosa", "rosa", "rosa"},
             {{30, 72},
              {0, 95},
              {0, 120},
              {20, 140},
              {26, 153},
              {26, 166},
              {15, 201},
              {15, 213},
              {15, 225},
              {15, 237},
              {15, 249},
              {15, 261},
              {0, 301},
              {15, 347},
              {15, 359},
              {15, 371}},
             {false, false, false, false, true, true}},
            {"senior-mezcla",
             "mezcla",
             257,
             {"normal", "normal", "normal", "elegida"},
             {"nota-1", "nota-2", "nota-3", "aviso-1", "aviso-2", "aviso-3", "aviso-4", "aviso-5", "aviso-6"},
             {"normal", "normal", "normal", "negro", "negro", "negro", "negro", "negro", "negro"},
             {{0, 72}, {0, 84}, {0, 96}, {0, 202}, {0, 214}, {0, 226}, {0, 238}, {0, 250}, {0, 262}},
             {false, false, false, false, false, false, true}},
            {"senior-mezcla-sin-maestro",
             "sin-permiso",
             257,
             {"normal", "normal", "prohibida", "elegida"},
             {"sin-permiso"},
             {"rosa"},
             {{0, 72}},
             {}}};
}

// What a document will bind of a button (events Task 10): the ids and labels of the game's texts.
struct SeniorButtonLook
{
    std::size_t id = 0;
    std::uint32_t label = 0;
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::string_view kind = "normal";
    FontKind font = FontKind::Normal;
};

// What a document will bind (events Task 10): every field of each page.
TEST_F(CastleViewsTest, EachSeniorPageHasItsFields)
{
    constexpr std::array<CastleButtonId, 7> Ids{CastleButtonId::NpcAct,         CastleButtonId::UpgradeLife,
                                                CastleButtonId::UpgradeDefense, CastleButtonId::UpgradeRecovery,
                                                CastleButtonId::ApplyTaxes,     CastleButtonId::TakeMoney,
                                                CastleButtonId::Craft};
    for (const SeniorPage& page : SeniorPages())
    {
        SCOPED_TRACE(page.state);
        const CastleSeniorView view = Senior(page.state);
        EXPECT_EQ(view.x, page.x);
        EXPECT_EQ(Castle().senior.x, page.x);
        EXPECT_EQ(Castle().senior.right, page.x + 320);
        EXPECT_TRUE(view.title.boxed);
        EXPECT_FALSE(view.title.text.empty());
        EXPECT_EQ(view.page, page.page);
        for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
        {
            EXPECT_EQ(view.tabs[tab].kind, page.tabs[tab]) << tab;
            EXPECT_TRUE(view.tabs[tab].label.boxed) << tab;
            EXPECT_FALSE(view.tabs[tab].label.text.empty()) << tab;
        }
        EXPECT_EQ(Slots(view.lines), page.slots);
        EXPECT_EQ(Kinds(view.lines), page.kinds);
        std::vector<std::pair<std::int32_t, std::int32_t>> places;
        for (const Client::CastleSiege::CastleTextView& line : view.lines)
            places.emplace_back(line.left - view.x, line.top);
        EXPECT_EQ(places, page.places);
        for (std::size_t button = 0; button < view.buttons.size(); ++button)
        {
            EXPECT_EQ(view.buttons[button].id, Ids[button]) << button;
            EXPECT_EQ(view.buttons[button].shown, page.buttons[button]) << button;
        }
        EXPECT_EQ(view.npcs.size(), page.page == "puertas" ? 6u : page.page == "estatuas" ? 4u : 0u);
        EXPECT_EQ(view.cells.size(), page.page == "mezcla" ? 32u : 0u);
        EXPECT_EQ(view.arrows, (std::array<std::string, 4>{"normal", "normal", "normal", "normal"}));
        EXPECT_FALSE(view.closeHelp.shown);
    }
    const CastleSeniorView help = Senior("senior-mezcla-ayuda-de-cerrar", {294, 407});
    EXPECT_TRUE(help.closeHelp.shown);
    EXPECT_FALSE(help.closeHelp.text.empty());
}

// The font and look of each shown button: disabled at full life and at level 3, and the craft's in bold.
TEST_F(CastleViewsTest, EachSeniorButtonHasItsFontAndLook)
{
    constexpr std::uint32_t Upgrade = 0x772ea44;
    constexpr std::string_view Off = "deshabilitado";
    const std::vector<std::pair<std::string_view, std::vector<SeniorButtonLook>>> pages{
        {"senior-puerta-1", {{0, 0x772f4d0, 520, 281}, {1, Upgrade, 565, 345}, {2, Upgrade, 565, 363}}},
        {"senior-puerta-1-muerta", {{0, 0x772f3a4, 520, 253}}},
        {"senior-puerta-nivel-3",
         {{0, 0x772f4d0, 520, 281, Off}, {1, Upgrade, 565, 345, Off}, {2, Upgrade, 565, 363, Off}}},
        {"senior-estatua-1",
         {{0, 0x772f4d0, 520, 296}, {1, Upgrade, 565, 345}, {2, Upgrade, 565, 363}, {3, Upgrade, 565, 381}}},
        {"senior-estatua-nivel-3",
         {{0, 0x772f4d0, 520, 296, Off},
          {1, Upgrade, 565, 345, Off},
          {2, Upgrade, 565, 363, Off},
          {3, Upgrade, 565, 381, Off}}},
        {"senior-impuestos-1", {{4, 0x770e1f4, 520, 181}, {5, 0x76ce66c, 520, 321}}},
        {"senior-mezcla", {{6, 0x76e8670, 327, 281, "normal", FontKind::Bold}}}};
    for (const auto& [state, buttons] : pages)
    {
        SCOPED_TRACE(state);
        const CastleSeniorView view = Senior(state);
        for (const SeniorButtonLook& expected : buttons)
        {
            SCOPED_TRACE(expected.id);
            const Client::CastleSiege::CastleButtonView& button = view.buttons.at(expected.id);
            EXPECT_TRUE(button.shown);
            EXPECT_EQ(button.font, expected.font);
            EXPECT_EQ(button.look.kind, expected.kind);
            EXPECT_EQ(button.look.left, expected.left);
            EXPECT_EQ(button.look.top, expected.top);
            const auto label = m_data->text->Text(Client::CastleSiege::CastleUi::TextId(expected.label));
            ASSERT_TRUE(label.has_value());
            EXPECT_EQ(button.look.label, Client::Core::DecodeWindows1252(*label));
        }
    }
}

// Records and permissions no packet of the states sends, set by hand: a document has to decide what to draw there.
TEST_F(CastleViewsTest, AnUnknownRecordAndAStatueAmongTheGatesSayWhatTheyAre)
{
    Clear();
    Open("senior-puerta-1");
    Castle().data.SetU32(Client::CastleSiege::FirstGateAt + Client::CastleSiege::NpcRecordBytes, 7);
    Castle().data.SetU32(Client::CastleSiege::FirstGateAt + 2 * Client::CastleSiege::NpcRecordBytes,
                         Client::CastleSiege::StatueType);
    FillFrame frame(MutableWorld(), *m_data->text);
    const CastleSeniorView view = Senior(frame);
    EXPECT_EQ(view.page, "puertas");
    ASSERT_EQ(view.npcs.size(), 6u);
    EXPECT_FALSE(view.npcs[1].shown);
    EXPECT_TRUE(view.npcs[2].shown);
    EXPECT_TRUE(view.npcs[2].statue);
    EXPECT_FALSE(view.npcs[3].statue);
}

TEST_F(CastleViewsTest, TheForbiddenTabCanBeTheOpenOne)
{
    Clear();
    Open("senior-sin-maestro");
    MutableWorld().Panels().delegated.castleSiegeListMode = 2;
    FillFrame frame(MutableWorld(), *m_data->text);
    const CastleSeniorView view = Senior(frame);
    EXPECT_EQ(view.page, "impuestos");
    EXPECT_EQ(view.tabs[2].kind, "prohibida");
}

// With ports, each window's view goes to them once and nothing else is drawn; without a `show`, only Senior's is
// drawn by the game.
TEST_F(CastleViewsTest, ThePortsTakeTheViews)
{
    std::vector<Client::CastleSiege::CastleLayer> shown;
    Client::CastleSiege::CastlePorts ports;
    ports.show = [&shown](Client::CastleSiege::CastleLayer layer, const Client::CastleSiege::CastleViews& views)
    {
        EXPECT_EQ(views.registration != nullptr, layer == Client::CastleSiege::CastleLayer::Registration);
        EXPECT_EQ(views.senior != nullptr, layer == Client::CastleSiege::CastleLayer::Senior);
        EXPECT_EQ(views.hunt != nullptr, layer == Client::CastleSiege::CastleLayer::Hunt);
        shown.push_back(layer);
        return true;
    };
    const Client::CastleSiege::CastlePorts none;
    using Client::CastleSiege::CastleLayer;
    for (const auto& [state, layer] :
         {std::pair{"registro-1-estado", CastleLayer::Registration}, std::pair{"senior-puerta-1", CastleLayer::Senior},
          std::pair{"caza-2", CastleLayer::Hunt}})
    {
        SCOPED_TRACE(state);
        for (const Client::CastleSiege::CastlePorts* given : {static_cast<const decltype(ports)*>(&ports), &none})
        {
            shown.clear();
            Clear();
            Open(state);
            Castle().windowPorts = given;
            FillFrame frame(MutableWorld(), *m_data->text);
            const auto done = Client::CastleSiege::DrawTheCastleWindows(frame.context, Castle());
            Castle().windowPorts = nullptr;
            ASSERT_TRUE(done.HasValue()) << done.Error();
            const bool taken = given == &ports;
            EXPECT_EQ(shown, taken ? std::vector<CastleLayer>{layer} : std::vector<CastleLayer>{});
            EXPECT_EQ(frame.sprites.Vertices().empty(), taken || layer != CastleLayer::Senior);
        }
    }
}

// 0x6694c0 chooses a tab by its number: with none of the four, no tab rises and the page is empty.
TEST_F(CastleViewsTest, ATabOutOfRangeChoosesNoTab)
{
    Open("senior-puerta-1");
    MutableWorld().Panels().delegated.castleSiegeListMode = 4;
    FillFrame frame(MutableWorld(), *m_data->text);
    const auto done = Client::CastleSiege::DrawTheCastleWindows(frame.context, Castle());
    ASSERT_TRUE(done.HasValue()) << done.Error();
    // A chosen tab's top is at 48 (of 480, y up in pixels); the others' at 50.
    const float chosenTop = 768.0f - 48.0f * 1.6f;
    for (const Client::Render::SpriteVertex& vertex : frame.sprites.Vertices())
        EXPECT_GT(std::abs(vertex.y - chosenTop), 0.5f);
    // And the view says so.
    FillFrame filled(MutableWorld(), *m_data->text);
    const CastleSeniorView view = Senior(filled);
    EXPECT_EQ(view.x, 450);
    EXPECT_TRUE(view.page.empty());
    for (const Client::CastleSiege::CastleTabView& tab : view.tabs)
        EXPECT_NE(tab.kind, "elegida");
}

// A failed fill draws nothing and keeps the writes made before it: the window's box.
TEST_F(CastleViewsTest, AFailedFillDrawsNothing)
{
    for (const auto& [state, title] : {std::pair{"registro-1-estado", 0x7726f38u},
                                       std::pair{"senior-puerta-1", 0x77316ccu}, std::pair{"caza-2", 0x773202cu}})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        Castle().registration.x = 0;
        Castle().huntZone.x = 0;
        Castle().senior.x = 0;
        FillFrame frame(MutableWorld(), *m_data->text);
        frame.context.texts = nullptr;
        const auto done = Client::CastleSiege::DrawTheCastleWindows(frame.context, Castle());
        ASSERT_FALSE(done.HasValue());
        const std::string text = std::to_string(Client::CastleSiege::CastleUi::TextId(title));
        EXPECT_NE(done.Error().find(text), std::string::npos) << done.Error();
        const std::string_view name = state;
        EXPECT_EQ(name == "caza-2"            ? Castle().huntZone.x
                  : name == "senior-puerta-1" ? Castle().senior.x
                                              : Castle().registration.x,
                  450);
        EXPECT_TRUE(frame.sprites.Vertices().empty());
    }
}
} // namespace
