#include "Gui/GuiHost.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr Core::PixelSize FullHd{1920, 1080};
// A dp is a reference unit: at 1920 × 1080 the Center canvas is 1,440 × 1,080, 2.25 pixels a unit, 240 from the left.
constexpr float FullHdUnit = 2.25f;
constexpr float FullHdCenterLeft = 240.0f;
// RmlUi lays boxes out on whole pixels: 50 dp at 2.25 is 112.5 pixels, drawn as 112 or 113.
constexpr float PixelSnap = 0.5f;

struct Bounds
{
    glm::vec2 min{std::numeric_limits<float>::max()};
    glm::vec2 max{std::numeric_limits<float>::lowest()};
};

// Where the commands' triangles land on the screen: their vertices plus their translation.
Bounds DrawnBounds(const Render::GuiDrawList& list)
{
    Bounds bounds;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
        {
            bounds.min = glm::min(bounds.min, vertex.position + command.translation);
            bounds.max = glm::max(bounds.max, vertex.position + command.translation);
        }
    }
    return bounds;
}

void ExpectBounds(const Bounds& bounds, glm::vec2 min, glm::vec2 max, float tolerance = 0.0f)
{
    EXPECT_NEAR(bounds.min.x, min.x, tolerance);
    EXPECT_NEAR(bounds.min.y, min.y, tolerance);
    EXPECT_NEAR(bounds.max.x, max.x, tolerance);
    EXPECT_NEAR(bounds.max.y, max.y, tolerance);
}

Render::CanvasTransform CenterOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Center);
}

Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

bool IsGuiImageSlot(std::uint16_t slot)
{
    return slot >= Render::FirstGuiImageTextureSlot.value &&
           slot < Render::FirstGuiImageTextureSlot.value + Render::GuiImageTextureSlotCount;
}

class GuiHostTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
    }

    // Opened, laid out and drawn once on the 640 × 480 Center canvas.
    WindowId OpenAndDraw(std::string_view path)
    {
        auto window = m_host->OpenDocument(path);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        const WindowId id = window.HasValue() ? window.Value() : WindowId{};
        m_host->Update();
        m_host->Render(id, CenterOf(Render::ReferenceScreen), m_list);
        return id;
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeClock m_clock;
    Tests::FakeTextureStore m_store;
    FolderSkinFiles m_skins{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList m_list;
    std::unique_ptr<GuiHost> m_host;
};

TEST_F(GuiHostTest, ADocumentRendersItsBoxesIntoTheList)
{
    OpenAndDraw("plain.rml");

    ASSERT_FALSE(m_list.Commands().empty());
    ExpectBounds(DrawnBounds(m_list), {0.0f, 0.0f}, {100.0f, 50.0f});
}

TEST_F(GuiHostTest, AMissingDocumentIsAnErrorAndTheLogSaysWhy)
{
    const auto window = m_host->OpenDocument("missing.rml");

    EXPECT_FALSE(window.HasValue());
    ASSERT_FALSE(window.HasValue());
    EXPECT_NE(window.Error().find("missing.rml"), std::string::npos) << window.Error();
    const bool logged = std::ranges::any_of(m_sink.lines, [](const std::string& line)
                                            { return line.find("missing.rml") != std::string::npos; });
    EXPECT_TRUE(logged);
}

TEST_F(GuiHostTest, ResizeMovesTheDocumentToTheNewCanvas)
{
    const WindowId window = OpenAndDraw("plain.rml");
    m_list.ClearCommands();

    m_host->Resize(FullHd);
    m_host->Update();
    m_host->Render(window, CenterOf(FullHd), m_list);

    ExpectBounds(DrawnBounds(m_list), {FullHdCenterLeft, 0.0f},
                 {FullHdCenterLeft + 100.0f * FullHdUnit, 50.0f * FullHdUnit}, PixelSnap);
}

TEST_F(GuiHostTest, AScissorFollowsTheDocumentToTheNewCanvas)
{
    const WindowId window = OpenAndDraw("clip.rml");
    m_list.ClearCommands();

    m_host->Resize(FullHd);
    m_host->Update();
    m_host->Render(window, CenterOf(FullHd), m_list);

    ASSERT_EQ(m_list.Commands().size(), 1u);
    const std::optional<Render::GuiScissor> scissor = m_list.Commands().front().scissor;
    ASSERT_TRUE(scissor.has_value());
    // The frame's 100 × 40 at (20, 10) dp, on whole pixels.
    EXPECT_NEAR(scissor->x, FullHdCenterLeft + 20.0f * FullHdUnit, 1.0f);
    EXPECT_NEAR(scissor->y, 10.0f * FullHdUnit, 1.0f);
    EXPECT_NEAR(scissor->width, 100.0f * FullHdUnit, 1.0f);
    EXPECT_NEAR(scissor->height, 40.0f * FullHdUnit, 1.0f);
}

TEST_F(GuiHostTest, AClickOnTheButtonIsTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_TRUE(m_host->MouseMove({80.0f, 25.0f}));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, false));
}

TEST_F(GuiHostTest, AClickOutsideEveryDocumentIsNotTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_FALSE(m_host->MouseMove({300.0f, 300.0f}));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
}

TEST_F(GuiHostTest, AClickOnADocumentsEmptyBodyIsNotTaken)
{
    OpenAndDraw("plain.rml");

    // Inside the body's 200 × 100, outside its panel's 100 × 50.
    EXPECT_FALSE(m_host->MouseMove({150.0f, 80.0f}));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
}

TEST_F(GuiHostTest, AReleaseOverADocumentAfterAPressOutsideIsNotTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_FALSE(m_host->MouseMove({300.0f, 300.0f}));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_TRUE(m_host->MouseMove({80.0f, 25.0f}));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
}

TEST_F(GuiHostTest, AReleaseOutsideAfterAPressOnADocumentIsTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_TRUE(m_host->MouseMove({80.0f, 25.0f}));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseMove({300.0f, 300.0f}));
    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, false));
}

TEST_F(GuiHostTest, TheMouseFindsTheDocumentOnItsCanvas)
{
    const WindowId window = OpenAndDraw("plain.rml");
    m_host->Resize(FullHd);
    m_host->Update();
    m_host->Render(window, CenterOf(FullHd), m_list);

    // The button's middle, (80, 25) dp, on the canvas; the same pixel is left of the canvas.
    EXPECT_TRUE(m_host->MouseMove({FullHdCenterLeft + 80.0f * FullHdUnit, 25.0f * FullHdUnit}));
    EXPECT_FALSE(m_host->MouseMove({80.0f, 25.0f}));
}

TEST_F(GuiHostTest, TheWheelIsTakenOnlyOverADocument)
{
    OpenAndDraw("plain.rml");

    ASSERT_TRUE(m_host->MouseMove({50.0f, 25.0f}));
    EXPECT_TRUE(m_host->Wheel(1.0f));
    ASSERT_FALSE(m_host->MouseMove({300.0f, 300.0f}));
    EXPECT_FALSE(m_host->Wheel(1.0f));
}

TEST_F(GuiHostTest, AKeyNoElementUsesIsNotTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_FALSE(m_host->Key(Input::Key::Escape, true, Input::InputState{}));
    EXPECT_FALSE(m_host->Key(Input::Key::Escape, false, Input::InputState{}));
}

TEST_F(GuiHostTest, AKeyAFocusedFieldUsesIsTaken)
{
    OpenAndDraw("field.rml");
    ASSERT_TRUE(m_host->MouseMove({10.0f, 10.0f}));
    ASSERT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
    ASSERT_TRUE(m_host->MouseButton(Input::MouseButton::Left, false));

    EXPECT_TRUE(m_host->Key(Input::Key::Backspace, true, Input::InputState{}));
}

// Offer routes Main's events: the window takes a press over its button, and the game gets the rest.
TEST_F(GuiHostTest, AnOfferedPressOverTheButtonIsTaken)
{
    OpenAndDraw("plain.rml");
    const Input::InputState input;

    EXPECT_FALSE(m_host->Offer({.kind = Input::InputEvent::Kind::Motion, .x = 80.0f, .y = 25.0f}, input));
    EXPECT_TRUE(
        m_host->Offer({.kind = Input::InputEvent::Kind::ButtonDown, .button = Input::MouseButton::Left}, input));
    EXPECT_TRUE(m_host->Offer({.kind = Input::InputEvent::Kind::ButtonUp, .button = Input::MouseButton::Left}, input));
}

// The game's cursor follows the mouse over the windows too.
TEST_F(GuiHostTest, AnOfferedMoveIsNeverTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_FALSE(m_host->Offer({.kind = Input::InputEvent::Kind::Motion, .x = 80.0f, .y = 25.0f}, Input::InputState{}));
}

TEST_F(GuiHostTest, AnOfferedPressOutsideEveryDocumentIsNotTaken)
{
    OpenAndDraw("plain.rml");
    const Input::InputState input;

    static_cast<void>(m_host->Offer({.kind = Input::InputEvent::Kind::Motion, .x = 300.0f, .y = 300.0f}, input));
    EXPECT_FALSE(
        m_host->Offer({.kind = Input::InputEvent::Kind::ButtonDown, .button = Input::MouseButton::Left}, input));
}

TEST_F(GuiHostTest, AnOfferedTextIsNotTaken)
{
    OpenAndDraw("plain.rml");

    EXPECT_FALSE(m_host->Offer({.kind = Input::InputEvent::Kind::Text, .text = "a"}, Input::InputState{}));
}

// Place puts a window on its canvas before it is drawn, so the mouse finds it there from the start.
TEST_F(GuiHostTest, APlacedWindowTakesTheMouseOnItsCanvasBeforeItIsDrawn)
{
    m_host->Resize(FullHd);
    auto window = m_host->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();

    m_host->Place(window.Value(), CenterOf(FullHd));

    EXPECT_TRUE(m_host->MouseMove({FullHdCenterLeft + 80.0f * FullHdUnit, 25.0f * FullHdUnit}));
}

// A window that comes under a still mouse takes it at once: the player's next press or wheel is its, not the game's.
TEST_F(GuiHostTest, AWindowOpenedUnderTheMouseTakesItsPress)
{
    const Input::InputState input;
    static_cast<void>(m_host->Offer({.kind = Input::InputEvent::Kind::Motion, .x = 80.0f, .y = 25.0f}, input));

    ASSERT_TRUE(m_host->OpenDocument("plain.rml").HasValue());

    EXPECT_TRUE(
        m_host->Offer({.kind = Input::InputEvent::Kind::ButtonDown, .button = Input::MouseButton::Left}, input));
}

TEST_F(GuiHostTest, AWindowOpenedUnderTheMouseTakesItsWheel)
{
    static_cast<void>(m_host->MouseMove({80.0f, 25.0f}));

    ASSERT_TRUE(m_host->OpenDocument("plain.rml").HasValue());

    EXPECT_TRUE(m_host->Wheel(1.0f));
}

// Opened on the Stretch canvas, where the mouse is on its empty body, and placed where its button is under the mouse.
TEST_F(GuiHostTest, AWindowPlacedUnderTheMouseTakesItsPress)
{
    m_host->Resize(FullHd);
    static_cast<void>(m_host->MouseMove({FullHdCenterLeft + 80.0f * FullHdUnit, 25.0f * FullHdUnit}));
    auto window = m_host->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();
    ASSERT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    ASSERT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));

    m_host->Place(window.Value(), CenterOf(FullHd));

    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
}

TEST_F(GuiHostTest, AReopenedWindowTakesThePressWhereTheMouseIs)
{
    const WindowId window = OpenAndDraw("plain.rml");
    ASSERT_TRUE(m_host->MouseMove({80.0f, 25.0f}));

    ASSERT_TRUE(m_host->Reopen(window).HasValue());

    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
}

// The mouse right of the document at 640 × 480 is over its button once the screen grows and the canvas moves.
TEST_F(GuiHostTest, AResizedWindowTakesThePressWhereTheMouseIs)
{
    OpenAndDraw("plain.rml");
    ASSERT_FALSE(m_host->MouseMove({FullHdCenterLeft + 80.0f * FullHdUnit, 25.0f * FullHdUnit}));

    m_host->Resize(FullHd);

    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
}

// A new interface size at the same screen size: Resize lays the windows out on their canvases of the new layout. At
// 150 % the Hud of 1920 × 1080 grows from 1,280 × 960 at (320, 120) to 1,440 × 1,080 at (240, 0): (300, 60) is on the
// panel only then.
TEST_F(GuiHostTest, ResizeAtTheSameSizeLaysTheWindowsOutForTheNewInterfaceSize)
{
    m_host->Resize(FullHd);
    auto window = m_host->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_host->Place(window.Value(), HudOf(FullHd));
    ASSERT_FALSE(m_host->MouseMove({300.0f, 60.0f}));
    const Tests::ScopedInterfaceScale larger(150);

    m_host->Resize(FullHd);

    EXPECT_TRUE(m_host->MouseButton(Input::MouseButton::Left, true));
}

TEST_F(GuiHostTest, ArtComesFromTheDataFolder)
{
    OpenAndDraw("art.rml");

    EXPECT_EQ(m_store.loadCalls, 1);
    ASSERT_EQ(m_store.loaded.size(), 1u);
    EXPECT_TRUE(IsGuiImageSlot(m_store.loaded.front()));
    const auto textured = std::ranges::count_if(m_list.Commands(), [this](const Render::GuiDrawCommand& command)
                                                { return command.texture == Render::TextureSlot{m_store.loaded[0]}; });
    EXPECT_EQ(textured, 1);
}

TEST_F(GuiHostTest, ClosingAWindowReleasesItsTextures)
{
    const WindowId window = OpenAndDraw("art.rml");
    ASSERT_EQ(m_store.loaded.size(), 1u);

    m_host->Close(window);

    EXPECT_EQ(m_store.released, m_store.loaded);
    EXPECT_EQ(m_store.Size(), 0u);
}

TEST_F(GuiHostTest, ArtSharedWithAWindowStillOpenStaysDrawn)
{
    const WindowId first = OpenAndDraw("art.rml");
    const WindowId second = OpenAndDraw("art.rml");

    m_host->Close(first);
    m_list.ClearCommands();
    m_host->Update();
    m_host->Render(second, CenterOf(Render::ReferenceScreen), m_list);

    ASSERT_EQ(m_list.Commands().size(), 1u);
    const std::optional<Render::TextureSlot> texture = m_list.Commands().front().texture;
    ASSERT_TRUE(texture.has_value());
    EXPECT_TRUE(m_store.Find(*texture).has_value());
}

TEST_F(GuiHostTest, ClosingAWindowReleasesItsMeshes)
{
    const WindowId window = OpenAndDraw("plain.rml");
    const std::vector<Render::GuiDrawCommand> drawn(m_list.Commands().begin(), m_list.Commands().end());
    ASSERT_FALSE(drawn.empty());

    m_host->Close(window);

    for (const Render::GuiDrawCommand& command : drawn)
    {
        EXPECT_TRUE(m_list.Vertices(command.mesh).empty());
    }
}

TEST_F(GuiHostTest, EachWindowListsTheFilesItReadAndItsArtTheLastDrawnFirst)
{
    const WindowId plain = OpenAndDraw("plain.rml");
    const WindowId art = OpenAndDraw("art.rml");

    const std::vector<GuiWindowFiles> files = m_host->OpenFiles();

    ASSERT_EQ(files.size(), 2u);
    EXPECT_EQ(files[0].window, art);
    EXPECT_EQ(files[0].skinFiles, std::vector<std::string>{"art.rml"});
    EXPECT_EQ(files[0].art, std::vector<std::string>{"Data/Interface/op1_stone.jpg"});
    EXPECT_EQ(files[1].window, plain);
    EXPECT_EQ(files[1].skinFiles, std::vector<std::string>{"plain.rml"});
    EXPECT_TRUE(files[1].art.empty());
}

TEST_F(GuiHostTest, ASecondHostIsRefused)
{
    const auto second = GuiHost::Create(
        GuiServices{
            .textures = m_store, .clock = m_clock, .log = m_log, .dataRoot = Tests::RepoDataDir(), .skins = m_skins},
        Render::ReferenceScreen);

    EXPECT_FALSE(second.HasValue());
}
} // namespace
} // namespace Client::Gui
