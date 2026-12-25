#include "CastleSiege/CastleWindowDrawing.h"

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
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The registration and hunting ground windows as views (events Task 7): what their fills read and write of the game.
// The ported drawing from those views is pinned by the recordings of data/castle/ (test_castle_scenes.cpp).
namespace
{
using Client::CastleSiege::CastleButtonId;
using Client::CastleSiege::CastleHuntView;
using Client::CastleSiege::CastleRegistrationView;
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
} // namespace
