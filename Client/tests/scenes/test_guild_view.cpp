#include "Core/PixelSize.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuildScenes.h"
#include "Kernel/HudState.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The guild's views (social Task 5): what the guild fills and shows the documents, and the drawing they make of it,
// which must equal the drawing recorded before the split (data/guild/quads.txt and handoff.txt), with the rand(), the
// DC, the controls and the uploads it leaves (data/guild/after.txt).
namespace
{
using Client::Tests::GuildCase;
using Client::Tests::GuildScene;
using Client::Tests::RecordedCase;

std::filesystem::path GuildData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "guild" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 5, Step 1: the quads of each state of support/GuildScenes.h (the guild window with its tabs, the "
    "guild\n"
    "master's window, the positions window and the war score) at 1024 x 768 and 1920 x 1080 on the canvas of its "
    "stage\n"
    "(Right, Hud and Stretch), as the ported drawing at 21684fb9 made them, with the batch's hand-off after each.";

constexpr std::string_view HandOffHeader =
    "social Task 5, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 5, Step 1: per state and size, what the ported drawing at 21684fb9 left besides its quads: the "
    "rand()\n"
    "state after it (the world's width, the own record's accesses), the DC's text colors and font (hud.textColors,\n"
    "hud.dcFont), the last text measure (0x77f31b8, 0x77f31bc), the old controls (bases, scrolls, choices, bars, "
    "labels,\n"
    "presses, the corner of the positions window, the name field) and the guild marks uploaded, in order.";

class GuildViewTest : public Client::Tests::GoldenDataTest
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

    // The vertices and the hand-off of `state` on `screen`, drawn by the HUD's function.
    RecordedCase Drawn(const GuildCase& state, Client::Core::PixelSize screen)
    {
        GuildScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        Client::Tests::DrawTheGuildPiece(scene, state);
        return RecordedCase{.name = std::format("{} {}", state.name, Client::Tests::PieceName(state.piece)),
                            .screen = screen,
                            .vertices = Client::Tests::VerticesOf(
                                scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::GuildTextureName(scene.store, slot); }),
                            .handOff = Client::Tests::HandOffOf(scene.sprites)};
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const GuildCase& state, Client::Core::PixelSize screen)
    {
        GuildScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        Client::Tests::DrawTheGuildPiece(scene, state);
        const Client::Kernel::HudState& hud = scene.world.Hud();
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} measure={}x{} | {} | "
                           "uploads={}",
                           state.name, Client::Tests::PieceName(state.piece), screen.width, screen.height,
                           scene.random.State(), Client::Render::BitsOf(hud.textColors.text),
                           Client::Render::BitsOf(hud.textColors.background), static_cast<int>(hud.dcFont),
                           hud.arrowsTextWidth, hud.arrowsTextHeight, Client::Tests::ControlsOf(scene),
                           Client::Tests::UploadsOf(scene));
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(GuildViewTest, TheSplitDrawsTheSameGuild)
{
    std::vector<RecordedCase> drawn;
    for (const GuildCase& state : Client::Tests::GuildStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::GuildScreens)
            drawn.push_back(Drawn(state, screen));
    }
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(GuildData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(GuildData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(GuildData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(GuildData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(GuildData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// Every state at both sizes leaves the rand(), the DC, the controls and the uploads as the ported drawing did.
TEST_F(GuildViewTest, TheFillsLeaveTheRandTheDcAndTheControlsAsTheyWere)
{
    std::vector<std::string> lines;
    for (const GuildCase& state : Client::Tests::GuildStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::GuildScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(GuildData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}
} // namespace
