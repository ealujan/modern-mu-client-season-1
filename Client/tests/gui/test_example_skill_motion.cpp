#include "Gui/BarWindows.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleBar.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// How the example skin's bar changes its skill: the list comes out from behind the panel, a frame slides over it, the
// icon runs like a belt and two lights go down its plate. The clock goes 10 ms a frame.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr int Skills = 5;
constexpr float Near = 0.7f;
constexpr float PanelTop = 432.0f;
constexpr float ListTop = 388.0f;
constexpr float ListLeft = 204.0f;
constexpr float CellWidth = 32.0f;
// The hero's icon's window, and where an icon is in its cell.
constexpr Box Window{274.0f, 442.5f, 294.0f, 470.5f};
constexpr float IconLeft = 6.0f;
constexpr float IconTop = 4.0f;
constexpr float Step = 21.0f;
constexpr std::string_view Atlas = "habilidades.png";
constexpr std::array<std::string_view, 3> ChangeArt{"cinta-sombra.png", "cinta-luces.png", "cinta-pulso.png"};

class ExampleSkillMotionTest : public testing::Test
{
protected:
    void SetUp() override
    {
        m_documents = std::make_unique<Tests::SkinDocuments>(Xga, Tests::SkinDocuments::FakeLetters, nullptr,
                                                             std::string(Example));
        m_windows = m_documents->OpenWindows<BarWindows>();
        ASSERT_NE(m_windows, nullptr);
        m_view.clock = 9000;
        m_view.skillShown = true;
        m_view.skill = SkillOf(1);
        Draw();
    }

    void TearDown() override
    {
        if (m_documents != nullptr)
            ExpectNoProblem(m_documents->sink);
    }

    // Each skill's cell of the atlas is its slot.
    [[nodiscard]] static Hud::BarSkill SkillOf(int slot)
    {
        return {.art = std::string(Hud::SkillArt), .cell = slot, .slot = slot};
    }

    void Open(int skills = Skills)
    {
        m_view.skillListOpen = true;
        for (int slot = 0; slot < skills; ++slot)
            m_view.skillList.push_back(SkillOf(slot));
    }

    void Choose(int slot)
    {
        m_view.skillListOpen = false;
        m_view.skillList.clear();
        m_view.skill = SkillOf(slot);
    }

    void Draw()
    {
        const Render::CanvasTransform hud = Tests::HudOf(Xga);
        m_documents->list.ClearCommands();
        m_windows->Show(Hud::BarLayer::Frente, m_view, hud);
        m_windows->Draw(Hud::BarLayer::Frente, hud, m_documents->list);
    }

    void Pass(std::uint32_t milliseconds)
    {
        constexpr std::uint32_t Frame = 10;
        for (std::uint32_t gone = 0; gone < milliseconds; gone += Frame)
        {
            m_documents->clock.Advance(std::chrono::milliseconds(Frame));
            m_view.clock += Frame;
            Draw();
        }
    }

    [[nodiscard]] std::vector<SkinPiece> Seen(std::string_view file) const
    {
        std::vector<SkinPiece> pieces = PiecesOfTheSkins(*m_documents, file, Xga);
        std::erase_if(pieces, [](const SkinPiece& piece) { return piece.color.a <= 0.0f || IsEmpty(piece.seen); });
        return pieces;
    }

    // The icon of that skill: the list's, over the panel, or the hero's, in it.
    [[nodiscard]] std::optional<SkinPiece> IconOf(int slot, bool inTheList) const
    {
        constexpr float Columns = 8.0f;
        for (const SkinPiece& piece : Seen(Atlas))
        {
            const bool isTheSkills = static_cast<int>(piece.from.x * Columns + 0.5f) == slot && piece.from.y < 0.01f;
            if (isTheSkills && (piece.seen.top < PanelTop) == inTheList)
                return piece;
        }
        return std::nullopt;
    }

    [[nodiscard]] float AlphaOf(std::string_view file) const
    {
        const std::vector<SkinPiece> pieces = Seen(file);
        return pieces.empty() ? 0.0f : pieces.front().color.a;
    }

    void ExpectAtRest(int slot) const
    {
        const std::vector<SkinPiece> icons = Seen(Atlas);
        ASSERT_EQ(icons.size(), 1u);
        const std::optional<SkinPiece> hero = IconOf(slot, false);
        ASSERT_TRUE(hero.has_value());
        EXPECT_TRUE(AreNear(hero->box, Window, Near)) << testing::PrintToString(hero->box);
        for (const std::string_view file : ChangeArt)
            EXPECT_TRUE(Seen(file).empty()) << file;
        EXPECT_TRUE(Seen("lista-marco.png").empty());
        EXPECT_TRUE(Seen("lista-destello.png").empty());
    }

    Hud::BarView m_view;
    std::unique_ptr<Tests::SkinDocuments> m_documents;
    std::unique_ptr<BarWindows> m_windows;
};

Box IconInTheList(int slot)
{
    const float left = ListLeft + CellWidth * static_cast<float>(slot) + IconLeft;
    return {left, ListTop + IconTop, left + 20.0f, ListTop + IconTop + 28.0f};
}

TEST_F(ExampleSkillMotionTest, AtRestThereIsOnlyTheHerosSkill)
{
    ExpectAtRest(1);
}

TEST_F(ExampleSkillMotionTest, TheListComesOutFromBehindThePanelAsADeck)
{
    Open();
    Pass(10);
    EXPECT_EQ(Seen(Atlas).size(), 1u);
    Pass(60);
    const std::optional<SkinPiece> first = IconOf(0, true);
    const std::optional<SkinPiece> middle = IconOf(2, true);
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(middle.has_value());
    EXPECT_NEAR(first->box.left, Window.left, Near);
    EXPECT_NEAR(middle->box.left, Window.left, Near);
    EXPECT_GT(middle->order, first->order);
    EXPECT_GT(first->box.top, ListTop + IconTop);
    EXPECT_LE(first->seen.bottom, PanelTop + Near);

    Pass(60);
    const std::optional<SkinPiece> opening = IconOf(0, true);
    ASSERT_TRUE(opening.has_value());
    EXPECT_LT(opening->box.left, Window.left - 5.0f);
    EXPECT_GT(opening->box.left, IconInTheList(0).left + 5.0f);

    Pass(290);
    for (int slot = 0; slot < Skills; ++slot)
    {
        const std::optional<SkinPiece> icon = IconOf(slot, true);
        ASSERT_TRUE(icon.has_value()) << slot;
        EXPECT_TRUE(AreNear(icon->box, IconInTheList(slot), Near)) << testing::PrintToString(icon->box);
    }
}

// Every row, and the raven's orders over them: none is seen before it comes out, nor once it is gone.
TEST_F(ExampleSkillMotionTest, EveryRowComesOutFromBehindThePanel)
{
    constexpr int TwoRows = 13;
    for (const bool chatFieldOpen : {false, true})
    {
        SCOPED_TRACE(chatFieldOpen);
        Open(TwoRows);
        m_view.chatFieldOpen = chatFieldOpen;
        m_view.ravenOrders.push_back({.art = std::string(Hud::CommandArt), .cell = 0, .slot = 0x78, .column = 0});
        Pass(10);
        EXPECT_EQ(Seen("celda.png").size(), 0u);
        // The frame is a little taller than a cell.
        for (const SkinPiece& frame : Seen("lista-marco.png"))
            EXPECT_GT(frame.seen.top, PanelTop - 1.5f);
        Pass(400);
        EXPECT_EQ(Seen("celda.png").size(), 14u);

        m_view.skillListOpen = false;
        m_view.skillList.clear();
        m_view.ravenOrders.clear();
        Pass(230);
        EXPECT_GT(Seen("celda.png").size(), 0u);
        for (const SkinPiece& cell : Seen("celda.png"))
            EXPECT_GT(cell.seen.top, PanelTop - 36.0f) << "it goes down behind the panel";
        Pass(100);
        EXPECT_TRUE(Seen("celda.png").empty());
    }
}

TEST_F(ExampleSkillMotionTest, ItsPlacesTakeTheMouseFromTheFirstMoment)
{
    Open();
    Pass(10);
    const auto box = m_windows->ZoneBox(Hud::BarZone::SkillList, 0);
    ASSERT_TRUE(box.has_value());
    EXPECT_FLOAT_EQ(box->left, ListLeft);
    EXPECT_FLOAT_EQ(box->top, ListTop);

    Pass(400);
    Choose(3);
    Pass(10);
    EXPECT_FALSE(m_windows->ZoneBox(Hud::BarZone::SkillList, 0).has_value());
    EXPECT_EQ(Seen(Atlas).size(), 6u);
}

TEST_F(ExampleSkillMotionTest, OneFrameIsOnTheHerosAndSlidesToTheOneUnderTheMouse)
{
    constexpr float FrameLeft = 4.0f;
    Open();
    Pass(400);
    const std::vector<SkinPiece> still = Seen("lista-marco.png");
    ASSERT_EQ(still.size(), 1u);
    EXPECT_NEAR(still.front().box.left, ListLeft + CellWidth - FrameLeft, Near);
    EXPECT_NEAR(still.front().box.top, ListTop - 5.0f, Near);

    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    static_cast<void>(m_documents->host->MouseMove({hud.X(ListLeft + 4.5f * CellWidth), hud.Y(ListTop + 18.0f)}));
    Pass(60);
    const float halfway = Seen("lista-marco.png").front().box.left;
    EXPECT_GT(halfway, ListLeft + CellWidth);
    EXPECT_LT(halfway, ListLeft + 4.0f * CellWidth - FrameLeft);
    Pass(100);
    EXPECT_NEAR(Seen("lista-marco.png").front().box.left, ListLeft + 4.0f * CellWidth - FrameLeft, Near);
    EXPECT_FLOAT_EQ(IconOf(4, true)->color.r, 1.0f);
    EXPECT_NEAR(IconOf(1, true)->color.r, 0.72f, 0.01f);
}

TEST_F(ExampleSkillMotionTest, AChosenSkillGathersTheListAndThenRunsInFromItsSide)
{
    Open();
    Pass(400);
    Choose(3);
    Pass(60);
    EXPECT_GT(AlphaOf("lista-destello.png"), 0.3f);
    EXPECT_TRUE(IconOf(1, false).has_value());
    EXPECT_FALSE(IconOf(3, false).has_value());

    Pass(130);
    const std::optional<SkinPiece> old = IconOf(1, false);
    const std::optional<SkinPiece> coming = IconOf(3, false);
    ASSERT_TRUE(old.has_value());
    ASSERT_TRUE(coming.has_value());
    EXPECT_LT(old->box.left, Window.left);
    EXPECT_NEAR(coming->box.left - old->box.left, Step, Near);
    EXPECT_GE(old->seen.left, Window.left - Near);
    EXPECT_LE(coming->seen.right, Window.right + Near);
    EXPECT_GT(AlphaOf("cinta-sombra.png"), 0.4f);
    EXPECT_GT(IconOf(0, true)->box.left, IconInTheList(0).left);

    Pass(130);
    EXPECT_FALSE(IconOf(0, true).has_value());
    EXPECT_TRUE(Seen("lista-marco.png").empty());
    Pass(1300);
    m_documents->list.ClearCommands();
    Draw();
    ExpectAtRest(3);
}

TEST_F(ExampleSkillMotionTest, AnEarlierSkillRunsInFromTheLeft)
{
    m_view.skill = SkillOf(0);
    Pass(110);
    const std::optional<SkinPiece> old = IconOf(1, false);
    const std::optional<SkinPiece> coming = IconOf(0, false);
    ASSERT_TRUE(old.has_value());
    ASSERT_TRUE(coming.has_value());
    EXPECT_GT(old->box.left, Window.left);
    EXPECT_NEAR(old->box.left - coming->box.left, Step, Near);
}

TEST_F(ExampleSkillMotionTest, TwoLightsGoDownThePlateAndItBeatsOnce)
{
    m_view.skill = SkillOf(4);
    Pass(290);
    EXPECT_TRUE(Seen("cinta-luces.png").empty());

    float down = -1.0f;
    for (int frame = 0; frame < 4; ++frame)
    {
        Pass(100);
        const std::vector<SkinPiece> lights = Seen("cinta-luces.png");
        ASSERT_EQ(lights.size(), 1u) << frame;
        EXPECT_TRUE(AreNear(lights.front().box, {267.0f, 435.5f, 301.0f, 477.5f}, Near));
        const float picture = lights.front().from.y * 16.0f + lights.front().from.x * 8.0f;
        EXPECT_GT(picture, down);
        down = picture;
    }
    Pass(40);
    EXPECT_TRUE(Seen("cinta-luces.png").empty());

    Pass(120);
    EXPECT_GT(AlphaOf("cinta-pulso.png"), 0.8f);
    Pass(600);
    ExpectAtRest(4);
}

TEST_F(ExampleSkillMotionTest, AChangeHalfwayGoesOnWithTheOneThatWasComing)
{
    m_view.skill = SkillOf(4);
    Pass(400);
    m_view.skill = SkillOf(2);
    Pass(80);
    EXPECT_TRUE(IconOf(4, false).has_value());
    EXPECT_FALSE(IconOf(1, false).has_value());
    EXPECT_TRUE(Seen("cinta-luces.png").empty());
    Pass(700);
    EXPECT_GT(AlphaOf("cinta-pulso.png"), 0.8f);
    Pass(600);
    ExpectAtRest(2);
}
} // namespace
} // namespace Client::GameGui
