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
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Session/RuntimeStates.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "support/CastleScenes.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <array>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <string_view>
#include <vector>

// The registration and hunting ground windows as views (events Task 7): what their fills read and write of the game.
// The ported drawing from those views is pinned by the recordings of data/castle/ (test_castle_scenes.cpp).
namespace
{
using Client::CastleSiege::CastleButtonId;
using Client::CastleSiege::CastleHuntView;
using Client::CastleSiege::CastleRegistrationView;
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
};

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
            {"registro-1-registrar", "inscripcion", {}, {}},
            {"registro-1-no-maestro", "aviso", notice, plain},
            {"registro-1-ya-registrado", "aviso", notice, plain},
            {"registro-3-1-marcas", "marcas", {"marcas", "propias", "inscriptas"}, Words(3, "normal")},
            {"registro-3-registrar", "aviso", notice, plain},
            {"registro--1-registrar", "aviso", notice, plain},
            {"registro-2-registrar", "aviso", notice, plain},
            {"registro-4-registrar", "aviso", {"aviso", "aviso-2"}, {"titulo", "titulo"}},
            {"registro-5-registrar", "aviso", notice, plain},
            {"registro-6-registrar", "aviso", notice, plain},
            {"registro-7-registrar", "aviso", notice, plain},
            {"registro-8-registrar", "aviso", notice, bold},
            {"registro-9-registrar", "aviso", notice, plain},
            {"registro-1-lista-3", "lista", headers, Words(4, "titulo")},
            {"registro-5-lista-3", "lista", registeredHeaders, Words(3, "titulo")},
            {"registro-2-lista", "lista", {}, {}},
            {"registro-8-lista", "lista", notice, bold}};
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
    }
}

TEST_F(CastleViewsTest, EachHuntModeHasItsSlotsKindsAndButtons)
{
    const std::vector<PageLooks> modes{
        {"caza-3",
         "administrador",
         {"cabeza", "nota-1", "nota-2", "nota-3", "casilla", "precio", "maximo", "paso-titulo", "paso"},
         {"titulo", "normal", "normal", "normal", "normal", "titulo", "normal", "normal", "normal"}},
        {"caza-1-con-zen", "visitante", {"precio", "entrada-1", "entrada-2"}, {"alcanza", "titulo", "titulo"}},
        {"caza-1-sin-zen", "visitante", {"precio", "entrada-1", "entrada-2"}, {"no-alcanza", "titulo", "titulo"}},
        {"caza-1-cerrada", "cerrada", {"cerrada-1", "cerrada-2", "cerrada-3", "cerrada-4"}, Words(4, "titulo")},
        {"caza-2", "simple", {"entrada-1"}, {"titulo"}}};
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
        if (view.mode != "administrador")
            continue;
        EXPECT_EQ(view.buttons[0].id, CastleButtonId::HuntCommit);
        EXPECT_EQ(view.buttons[1].id, CastleButtonId::HuntPlus);
        EXPECT_EQ(view.buttons[2].id, CastleButtonId::HuntMinus);
    }
}

// The font of each text of a window, B or N in the order drawn: the fake letters cannot tell them apart.
TEST_F(CastleViewsTest, EachTextOfTheWindowsHasItsFont)
{
    // The registration's title, two owners and three tabs.
    const std::string head = "BBBBBB";
    const std::vector<std::pair<std::string_view, std::string>> fonts{
        {"registro-1-estado", head + "NNNNNN"},
        {"registro-1-registrar", head + "N"},
        {"registro-3-1-marcas", head + "NNNN"},
        {"registro-2-registrar", head + "N"},
        {"registro-4-registrar", head + "BB"},
        {"registro-8-registrar", head + "B"},
        // The list tab's button: normal after a list, bold without one.
        {"registro-5-lista-3", head + "BBB" + "NNN" + "NNN" + "NNN" + "N"},
        {"registro-2-lista", head + "B"},
        {"registro-8-lista", head + "BB"},
        {"caza-3", "BBNNNNNBNNNNNNN"},
        {"caza-1-con-zen", "BBBBB"},
        {"caza-1-cerrada", "BBBBBB"},
        {"caza-2", "BBB"}};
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

// With ports, each window's view goes to them once and nothing else is drawn; without a `show`, the game draws it.
TEST_F(CastleViewsTest, ThePortsTakeTheViews)
{
    std::vector<Client::CastleSiege::CastleLayer> shown;
    Client::CastleSiege::CastlePorts ports;
    ports.show = [&shown](Client::CastleSiege::CastleLayer layer, const Client::CastleSiege::CastleViews& views)
    {
        EXPECT_EQ(views.registration != nullptr, layer == Client::CastleSiege::CastleLayer::Registration);
        EXPECT_EQ(views.hunt != nullptr, layer == Client::CastleSiege::CastleLayer::Hunt);
        shown.push_back(layer);
    };
    const Client::CastleSiege::CastlePorts none;
    using Client::CastleSiege::CastleLayer;
    for (const auto& [state, layer] :
         {std::pair{"registro-1-estado", CastleLayer::Registration}, std::pair{"caza-2", CastleLayer::Hunt}})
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
            EXPECT_EQ(frame.sprites.Vertices().empty(), taken);
        }
    }
}

// A failed fill draws nothing and keeps the writes made before it: the window's box.
TEST_F(CastleViewsTest, AFailedFillDrawsNothing)
{
    for (const auto& [state, title] : {std::pair{"registro-1-estado", 0x7726f38u}, std::pair{"caza-2", 0x773202cu}})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        Castle().registration.x = 0;
        Castle().huntZone.x = 0;
        FillFrame frame(MutableWorld(), *m_data->text);
        frame.context.texts = nullptr;
        const auto done = Client::CastleSiege::DrawTheCastleWindows(frame.context, Castle());
        ASSERT_FALSE(done.HasValue());
        const std::string text = std::to_string(Client::CastleSiege::CastleUi::TextId(title));
        EXPECT_NE(done.Error().find(text), std::string::npos) << done.Error();
        EXPECT_EQ(state == std::string_view("caza-2") ? Castle().huntZone.x : Castle().registration.x, 450);
        EXPECT_TRUE(frame.sprites.Vertices().empty());
    }
}
} // namespace
