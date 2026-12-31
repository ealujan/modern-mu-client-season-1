#include "Gui/GuiHost.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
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
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize FourK{3840, 2160};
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

// borde.rml's zone `skill`, in dp: 32 × 36 at (304, 444), the bar's skill button.
constexpr glm::vec2 SkillTopLeft{304.0f, 444.0f};
constexpr glm::vec2 SkillBottomRight{336.0f, 480.0f};
constexpr glm::vec2 SkillMiddle{320.0f, 462.0f};
// Left of it, on the same row.
constexpr glm::vec2 LeftOfSkill{300.0f, 462.0f};
// How far a walk goes past each edge of a zone, in pixels.
constexpr int EdgeWalk = 3;

// What InZone answered over a walk: how many pixels are in the zone, and the first ("x, y") where it answered
// otherwise.
struct EdgeWalkResult
{
    int inside = 0;
    std::string firstWrong;
};

// The pixel a reference point falls in on `canvas`.
glm::vec2 PixelOf(const Render::CanvasTransform& canvas, glm::vec2 reference)
{
    return {std::floor(canvas.X(reference.x)), std::floor(canvas.Y(reference.y))};
}

bool IsGuiImageSlot(std::uint16_t slot)
{
    return slot >= Render::FirstGuiImageTextureSlot.value &&
           slot < Render::FirstGuiImageTextureSlot.value + Render::GuiImageTextureSlotCount;
}

// The texture's rows of texels inside `uv`.
std::vector<std::uint8_t> Texels(const Data::Textures::Texture& texture, const Bounds& uv)
{
    constexpr std::size_t Channels = 4;
    const auto width = static_cast<float>(texture.textureWidth);
    const auto height = static_cast<float>(texture.textureHeight);
    const auto left = static_cast<std::size_t>(std::lround(uv.min.x * width));
    const auto right = static_cast<std::size_t>(std::lround(uv.max.x * width));
    const auto bottom = static_cast<std::size_t>(std::lround(uv.max.y * height));
    std::vector<std::uint8_t> texels;
    for (auto row = static_cast<std::size_t>(std::lround(uv.min.y * height)); row < bottom; ++row)
    {
        const auto* at = texture.pixels.data() + (row * static_cast<std::size_t>(width) + left) * Channels;
        texels.insert(texels.end(), at, at + (right - left) * Channels);
    }
    return texels;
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
        m_pixeles.Zone("zona");
    }

    // The host again, with `skin`'s documents first.
    void UseSkin(std::string skin)
    {
        m_host.reset();
        auto host = GuiHost::Create(GuiServices{.textures = m_store,
                                                .clock = m_clock,
                                                .log = m_log,
                                                .dataRoot = Tests::RepoDataDir(),
                                                .skins = m_skins,
                                                .skin = std::move(skin)},
                                    Render::ReferenceScreen);
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
    }

    // Opened and placed on `canvas`, not drawn.
    WindowId OpenOn(std::string_view path, const Render::CanvasTransform& canvas)
    {
        auto window = m_host->OpenDocument(path);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        const WindowId id = window.HasValue() ? window.Value() : WindowId{};
        m_host->Place(id, canvas);
        return id;
    }

    // Whether the mouse, moved to the pixel of `reference` on `canvas`, is in the window's zone.
    [[nodiscard]] bool InZoneAt(WindowId window, const Render::CanvasTransform& canvas, glm::vec2 reference)
    {
        static_cast<void>(m_host->MouseMove(PixelOf(canvas, reference)));
        return m_host->InZone(window, "skill");
    }

    // Every pixel from EdgeWalk before each edge of borde.rml's zone to EdgeWalk after it, the mouse moved there.
    EdgeWalkResult WalkTheSkillZone(WindowId window, const Render::CanvasTransform& canvas)
    {
        const glm::vec2 first = PixelOf(canvas, SkillTopLeft) - static_cast<float>(EdgeWalk);
        const glm::vec2 last = PixelOf(canvas, SkillBottomRight) + static_cast<float>(EdgeWalk);
        EdgeWalkResult result;
        for (float y = first.y; y <= last.y; y += 1.0f)
        {
            for (float x = first.x; x <= last.x; x += 1.0f)
            {
                const glm::vec2 reference = canvas.ToReference({x, y});
                const bool in = reference.x >= SkillTopLeft.x && reference.x < SkillBottomRight.x &&
                                reference.y >= SkillTopLeft.y && reference.y < SkillBottomRight.y;
                static_cast<void>(m_host->MouseMove({x, y}));
                if (m_host->InZone(window, "skill") != in && result.firstWrong.empty())
                {
                    result.firstWrong = std::format("{}, {}", x, y);
                }
                result.inside += in ? 1 : 0;
            }
        }
        return result;
    }

    // The log's lines that have both texts.
    [[nodiscard]] std::size_t LinesWith(std::string_view text, std::string_view other) const
    {
        return static_cast<std::size_t>(std::ranges::count_if(
            m_sink.lines, [text, other](const std::string& line)
            { return line.find(text) != std::string::npos && line.find(other) != std::string::npos; }));
    }

    // Whether the texture is the 4 × 1 picture of the test skin propia.
    [[nodiscard]] bool PngSizeIs4By1(Render::TextureSlot slot) const
    {
        const auto texture = m_store.Find(slot);
        return texture.has_value() && texture->texture.textureWidth == 4 && texture->texture.textureHeight == 1;
    }

    // The commands drawn with a texture that is not propia's picture: the pages RmlUi generated for its letters.
    [[nodiscard]] std::vector<Render::GuiDrawCommand> LetterCommands() const
    {
        std::vector<Render::GuiDrawCommand> letters;
        for (const Render::GuiDrawCommand& command : m_list.Commands())
        {
            if (command.texture.has_value() && IsGuiImageSlot(command.texture->value) &&
                !PngSizeIs4By1(*command.texture))
            {
                letters.push_back(command);
            }
        }
        return letters;
    }

    // The texels under each glyph of the letter commands, as their slots hold them now: what drawing the list shows.
    [[nodiscard]] std::vector<std::vector<std::uint8_t>> LetterTexels() const
    {
        constexpr std::size_t QuadIndices = 6;
        std::vector<std::vector<std::uint8_t>> glyphs;
        for (const Render::GuiDrawCommand& command : LetterCommands())
        {
            const auto page = m_store.Find(*command.texture);
            const auto vertices = m_list.Vertices(command.mesh);
            const auto indices = m_list.Indices(command.mesh);
            for (std::size_t first = 0; first + QuadIndices <= indices.size(); first += QuadIndices)
            {
                Bounds uv;
                for (std::size_t at = first; at < first + QuadIndices; ++at)
                {
                    uv.min = glm::min(uv.min, vertices[indices[at]].uv);
                    uv.max = glm::max(uv.max, vertices[indices[at]].uv);
                }
                glyphs.push_back(page.has_value() ? Texels(page->texture, uv) : std::vector<std::uint8_t>{});
            }
        }
        return glyphs;
    }

    // How tall the letters of the last draw are, in pixels.
    [[nodiscard]] float LetterHeight() const
    {
        Bounds bounds;
        for (const Render::GuiDrawCommand& command : LetterCommands())
        {
            for (const Render::GuiVertex& vertex : m_list.Vertices(command.mesh))
            {
                bounds.min = glm::min(bounds.min, vertex.position + command.translation);
                bounds.max = glm::max(bounds.max, vertex.position + command.translation);
            }
        }
        return bounds.max.y - bounds.min.y;
    }

    // Each glyph quad is as many pixels as the page's texels its uv covers: nothing is stretched.
    void ExpectLettersAreDrawnOneToOne() const
    {
        constexpr std::size_t QuadIndices = 6;
        const std::vector<Render::GuiDrawCommand> letters = LetterCommands();
        ASSERT_FALSE(letters.empty());
        for (const Render::GuiDrawCommand& command : letters)
        {
            const auto page = m_store.Find(*command.texture);
            ASSERT_TRUE(page.has_value());
            const auto vertices = m_list.Vertices(command.mesh);
            const auto indices = m_list.Indices(command.mesh);
            for (std::size_t first = 0; first + QuadIndices <= indices.size(); first += QuadIndices)
            {
                Bounds position;
                Bounds uv;
                for (std::size_t at = first; at < first + QuadIndices; ++at)
                {
                    const Render::GuiVertex& vertex = vertices[indices[at]];
                    position.min = glm::min(position.min, vertex.position);
                    position.max = glm::max(position.max, vertex.position);
                    uv.min = glm::min(uv.min, vertex.uv);
                    uv.max = glm::max(uv.max, vertex.uv);
                }
                EXPECT_NEAR(position.max.x - position.min.x,
                            (uv.max.x - uv.min.x) * static_cast<float>(page->texture.textureWidth), 1.0f);
                EXPECT_NEAR(position.max.y - position.min.y,
                            (uv.max.y - uv.min.y) * static_cast<float>(page->texture.textureHeight), 1.0f);
            }
        }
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
    // Before the host, so they outlive it: the host releases its meshes from the list, and a window keeps its model.
    Render::GuiDrawList m_list;
    GuiModel m_zonas{"zonas"};
    GuiModel m_pixeles{"pixeles"};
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

// Where a window lies, for a caller that lays it out only when it is elsewhere (the bar's windows): the screen's
// Stretch canvas from Open, then Place's, then the one Resize follows to.
TEST_F(GuiHostTest, CanvasOfIsWhereTheWindowLies)
{
    m_host->Resize(FullHd);
    auto window = m_host->OpenDocument("plain.rml");
    ASSERT_TRUE(window.HasValue()) << window.Error();
    EXPECT_EQ(m_host->CanvasOf(window.Value()), Render::ScreenLayout::For(FullHd).Transform(Render::Canvas::Stretch));

    m_host->Place(window.Value(), HudOf(FullHd));
    EXPECT_EQ(m_host->CanvasOf(window.Value()), HudOf(FullHd));

    m_host->Resize(Xga);
    EXPECT_EQ(m_host->CanvasOf(window.Value()), HudOf(Xga));
    m_host->Close(window.Value());
    EXPECT_EQ(m_host->CanvasOf(window.Value()), std::nullopt);
}

// solapadas.rml: `a`, 40 × 20 dp at (10, 10); `b`, index 2, 40 × 20 at (30, 20); `oculta`, where `a` is, not shown.
TEST_F(GuiHostTest, InZoneAnswersForEachZone)
{
    const WindowId window = OpenAndDraw("solapadas.rml");

    ASSERT_TRUE(m_host->MouseMove({35.0f, 25.0f}));
    EXPECT_TRUE(m_host->InZone(window, "a"));
    EXPECT_TRUE(m_host->InZone(window, "b"));
    EXPECT_TRUE(m_host->InZone(window, "b", 2));
    EXPECT_FALSE(m_host->InZone(window, "b", 1));
    ASSERT_TRUE(m_host->MouseMove({15.0f, 15.0f}));
    EXPECT_TRUE(m_host->InZone(window, "a"));
    EXPECT_FALSE(m_host->InZone(window, "b"));
    ASSERT_FALSE(m_host->MouseMove({5.0f, 5.0f}));
    EXPECT_FALSE(m_host->InZone(window, "a"));
    EXPECT_FALSE(m_host->InZone(window, "b"));
}

TEST_F(GuiHostTest, AZoneNotShownIsNeverIn)
{
    const WindowId window = OpenAndDraw("solapadas.rml");

    ASSERT_TRUE(m_host->MouseMove({15.0f, 15.0f}));

    EXPECT_FALSE(m_host->InZone(window, "oculta"));
}

// borde.rml's zone as a box, in the reference units of the canvas: where the game's rectangle is.
constexpr GuiBox SkillBox{.left = 304.0f, .top = 444.0f, .right = 336.0f, .bottom = 480.0f};

TEST_F(GuiHostTest, AZoneBoxIsItsReferenceBox)
{
    m_host->Resize(Xga);
    const WindowId window = OpenOn("borde.rml", CenterOf(Xga));
    m_host->Update(window);

    EXPECT_EQ(m_host->ZoneBox(window, "skill"), SkillBox);
}

TEST_F(GuiHostTest, AZoneBoxFollowsPlaceAndResize)
{
    m_host->Resize(Xga);
    const WindowId window = OpenOn("borde.rml", CenterOf(Xga));
    m_host->Update(window);
    m_host->Place(window, HudOf(Xga));
    EXPECT_EQ(m_host->ZoneBox(window, "skill"), SkillBox);

    m_host->Resize({1600, 900});
    EXPECT_EQ(m_host->ZoneBox(window, "skill"), SkillBox);

    const Tests::ScopedInterfaceScale larger(150);
    m_host->Resize({1600, 900});
    EXPECT_EQ(m_host->ZoneBox(window, "skill"), SkillBox);
}

TEST_F(GuiHostTest, AHiddenOrUnknownZoneHasNoBox)
{
    const WindowId window = OpenAndDraw("solapadas.rml");

    EXPECT_EQ(m_host->ZoneBox(window, "oculta"), std::nullopt);
    EXPECT_EQ(m_host->ZoneBox(window, "nada"), std::nullopt);
    EXPECT_EQ(m_host->ZoneBox(window, "b", 1), std::nullopt);
    EXPECT_EQ(m_host->ZoneBox(WindowId{999}, "a"), std::nullopt);
    EXPECT_TRUE(m_host->ZoneBox(window, "a").has_value());
}

// zonas-indices.rml: one 20 × 10 zone `skill` for each item of `lista`, index it_index, at (10, 5 + 20 × index).
TEST_F(GuiHostTest, AZoneBoxOfAListItemByIndex)
{
    std::vector<std::string> lista{"uno", "dos", "tres"};
    m_zonas.Zone("skill");
    m_zonas.Bind("lista", &lista);
    const auto window = m_host->Open("zonas-indices", m_zonas);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_host->Update(window.Value());

    EXPECT_EQ(m_host->ZoneBox(window.Value(), "skill", 2),
              (GuiBox{.left = 10.0f, .top = 45.0f, .right = 30.0f, .bottom = 55.0f}));
    EXPECT_EQ(m_host->ZoneBox(window.Value(), "skill"),
              (GuiBox{.left = 10.0f, .top = 5.0f, .right = 30.0f, .bottom = 15.0f}));
    EXPECT_EQ(m_host->ZoneBox(window.Value(), "skill", 3), std::nullopt);
}

TEST_F(GuiHostTest, AZoneFollowsItsModelWithoutAnUpdate)
{
    std::vector<std::string> lista{"uno"};
    m_zonas.Zone("skill");
    m_zonas.Bind("lista", &lista);
    const auto window = m_host->Open("zonas-indices", m_zonas);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    const auto other = m_host->Open("zonas-indices", m_zonas);
    ASSERT_TRUE(other.HasValue()) << other.Error();

    lista.push_back("dos");
    m_zonas.Changed("lista");

    constexpr GuiBox Second{.left = 10.0f, .top = 25.0f, .right = 30.0f, .bottom = 35.0f};
    EXPECT_EQ(m_host->ZoneBox(window.Value(), "skill", 1), Second);
    EXPECT_EQ(m_host->ZoneBox(other.Value(), "skill", 1), Second);
}

// At 1.6 pixels a unit (1024 × 768) RmlUi lays the zone out from pixel 486 or 487, for 304 dp is 486.4 pixels; at 2.25
// (1920 × 1080) every edge is a whole pixel. Either way the zone is where the game's mouse is, the reference point of
// the pixel, from 304 included to 336 left out.
TEST_F(GuiHostTest, ZoneEdgesAreHalfOpen)
{
    m_host->Resize(Xga);
    const WindowId window = OpenOn("borde.rml", CenterOf(Xga));
    const EdgeWalkResult xga = WalkTheSkillZone(window, CenterOf(Xga));
    m_host->Resize(FullHd);
    m_host->Place(window, CenterOf(FullHd));
    const EdgeWalkResult fullHd = WalkTheSkillZone(window, CenterOf(FullHd));

    EXPECT_EQ(xga.firstWrong, "");
    // Columns 487 to 537, rows 711 to 767.
    EXPECT_EQ(xga.inside, 51 * 57);
    EXPECT_EQ(fullHd.firstWrong, "");
    // 32 and 36 units of 2.25 pixels.
    EXPECT_EQ(fullHd.inside, 72 * 81);
}

TEST_F(GuiHostTest, ZonesFollowTheCanvas)
{
    m_host->Resize(FullHd);
    const WindowId window = OpenOn("borde.rml", CenterOf(FullHd));
    ASSERT_TRUE(InZoneAt(window, CenterOf(FullHd), SkillMiddle));
    ASSERT_FALSE(InZoneAt(window, CenterOf(FullHd), LeftOfSkill));

    m_host->Place(window, HudOf(FullHd));

    EXPECT_TRUE(InZoneAt(window, HudOf(FullHd), SkillMiddle));
    EXPECT_FALSE(InZoneAt(window, HudOf(FullHd), LeftOfSkill));

    m_host->Resize(Xga);

    EXPECT_TRUE(InZoneAt(window, HudOf(Xga), SkillMiddle));
    EXPECT_FALSE(InZoneAt(window, HudOf(Xga), LeftOfSkill));
}

// The bar's documents: the game keeps every press, and asks the zones.
TEST_F(GuiHostTest, ABodyWithoutPointerEventsTakesNothing)
{
    const WindowId window = OpenAndDraw("sin-puntero.rml");

    EXPECT_FALSE(m_host->MouseMove({80.0f, 25.0f}));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, true));
    EXPECT_FALSE(m_host->MouseButton(Input::MouseButton::Left, false));
    EXPECT_FALSE(m_host->Wheel(1.0f));
    EXPECT_TRUE(m_host->InZone(window, "skill"));
}

// ajena's zonas.rml names `nada`, which the model lacks: season1's opens instead, as for a field the model lacks.
TEST_F(GuiHostTest, AnUnknownZoneWarns)
{
    UseSkin("ajena");
    m_zonas.Zone("skill");

    const auto window = m_host->Open("zonas", m_zonas);

    ASSERT_TRUE(window.HasValue()) << window.Error();
    EXPECT_EQ(LinesWith("skins/ajena/zonas.rml", "nada"), 1u);
}

// zonas-lista.rml names `nada`, which the model lacks, inside a data-for. RmlUi keeps a data-for's contents out of the
// document until the list has items, so the window opens with an empty list and nothing to check; the zone is warned
// about once, when a copy of it first reaches the layout (GuiZones::Collect), however many items and updates follow.
TEST_F(GuiHostTest, AZoneInADataForIsCheckedWhenItsCopyAppears)
{
    std::vector<std::string> lista;
    m_zonas.Zone("skill");
    m_zonas.Bind("lista", &lista);

    const auto window = m_host->Open("zonas-lista", m_zonas);

    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_host->Update();
    EXPECT_EQ(LinesWith("mu-zone=\"nada\"", "no such zone"), 0u);
    lista = {"uno", "dos"};
    m_zonas.Changed("lista");
    m_host->Update();
    m_host->Update();
    EXPECT_EQ(LinesWith("mu-zone=\"nada\"", "no such zone"), 1u);
    EXPECT_EQ(LinesWith("mu-zone=\"skill\"", "no such zone"), 0u);
}

// chicas.rml: `vacia` is 0 dp wide, `porcentaje` and `en-px` are not in dp, `sin-ancho` has no width, `baja` is 0 dp
// high, `buena` is fine. Each of the first five warns once, however many updates go by.
TEST_F(GuiHostTest, AZoneThatCountsZeroWarnsOnce)
{
    OpenAndDraw("chicas.rml");
    m_host->Update();

    for (const char* zone : {"vacia", "porcentaje", "en-px", "sin-ancho", "baja"})
    {
        EXPECT_EQ(LinesWith(std::format("mu-zone=\"{}\"", zone), "empty"), 1u) << zone;
    }
    EXPECT_EQ(LinesWith("mu-zone=\"buena\"", "empty"), 0u);
}

// A window's document is loaded while its model still has its first values: a box whose size the game gives is 0 then.
TEST_F(GuiHostTest, AZoneTheGameSizesDoesNotWarnAtTheOpening)
{
    float ancho = 0.0f;
    GuiModel model{"medida"};
    model.Zone("skill");
    model.Bind("ancho", &ancho);

    const auto window = m_host->Open("medida", model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    m_host->Update(); // A frame before the game fills the window.
    m_host->Place(window.Value(), CenterOf(Render::ReferenceScreen));
    ancho = 20.0f;
    model.Changed("ancho");
    m_host->Update(window.Value());
    m_host->Render(window.Value(), CenterOf(Render::ReferenceScreen), m_list);

    EXPECT_EQ(LinesWith("mu-zone=\"skill\"", "empty"), 0u);
}

TEST_F(GuiHostTest, AZoneStillEmptyWhenItsWindowIsDrawnWarnsOnce)
{
    float ancho = 0.0f;
    GuiModel model{"medida"};
    model.Zone("skill");
    model.Bind("ancho", &ancho);

    const auto window = m_host->Open("medida", model);
    ASSERT_TRUE(window.HasValue()) << window.Error();
    for (int frame = 0; frame < 2; ++frame)
    {
        m_host->Update();
        m_host->Render(window.Value(), CenterOf(Render::ReferenceScreen), m_list);
    }

    EXPECT_EQ(LinesWith("mu-zone=\"skill\"", "empty"), 1u);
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

// The test skin propia: propia.rml has an image of its folder and "Maná" in the letters of its style sheet.
constexpr std::string_view PropiaDocument = "skins/propia/propia.rml";

TEST_F(GuiHostTest, ASkinsImageDrawsItsArt)
{
    const WindowId window = OpenAndDraw(PropiaDocument);

    const std::vector<GuiWindowFiles> files = m_host->OpenFiles();
    ASSERT_EQ(files.size(), 1u);
    EXPECT_EQ(files[0].window, window);
    EXPECT_EQ(files[0].art, std::vector<std::string>{"skins/propia/cuadro.png"});
    ASSERT_FALSE(m_list.Commands().empty());
    const bool drawn = std::ranges::any_of(m_list.Commands(), [this](const Render::GuiDrawCommand& command)
                                           { return command.texture.has_value() && PngSizeIs4By1(*command.texture); });
    EXPECT_TRUE(drawn);
}

TEST_F(GuiHostTest, ASkinsLettersLoadFromBesideItsStyleSheet)
{
    OpenAndDraw(PropiaDocument);

    const bool warned =
        std::ranges::any_of(m_sink.levels, [](Core::LogLevel level)
                            { return level == Core::LogLevel::Warning || level == Core::LogLevel::Error; });
    EXPECT_FALSE(warned);
    const std::vector<GuiWindowFiles> files = m_host->OpenFiles();
    ASSERT_EQ(files.size(), 1u);
    EXPECT_NE(std::ranges::find(files[0].skinFiles, "skins/propia/letra.ttf"), files[0].skinFiles.end());
    EXPECT_FALSE(LetterCommands().empty());
}

// propia's letters with characters propia.rml does not use: RmlUi makes the font's page again to add them.
constexpr std::string_view NewLettersDocument = "skins/propia/nuevas.rml";

// The list is drawn after every window has written into it: the letters of the first window must still be in the slot
// its commands name when the second one has made the page again (RmlUi releases the old page there and then).
TEST_F(GuiHostTest, LettersDrawnBeforeAPageIsMadeAgainStayInTheirSlot)
{
    const WindowId first = OpenAndDraw(PropiaDocument);
    m_list.ClearCommands();
    m_host->Update();
    m_host->Render(first, CenterOf(Render::ReferenceScreen), m_list);
    const std::vector<std::vector<std::uint8_t>> alone = LetterTexels();
    ASSERT_FALSE(alone.empty());
    m_list.ClearCommands();

    const auto second = m_host->OpenDocument(NewLettersDocument);
    ASSERT_TRUE(second.HasValue()) << second.Error();
    m_host->Update();
    m_host->Render(first, CenterOf(Render::ReferenceScreen), m_list);
    const std::size_t firstLetters = LetterCommands().size();
    m_host->Render(second.Value(), CenterOf(Render::ReferenceScreen), m_list);

    ASSERT_GT(LetterCommands().size(), firstLetters) << "the second window drew no letters";
    std::vector<std::vector<std::uint8_t>> together = LetterTexels();
    together.resize(alone.size());
    EXPECT_TRUE(together == alone) << "the first window's letters changed under its commands";
}

// The page that was replaced is given back once the list that used it has been drawn: nothing stays behind.
TEST_F(GuiHostTest, AReplacedLetterPageIsReleasedAfterItsListIsDrawn)
{
    const WindowId first = OpenAndDraw(PropiaDocument);
    const auto second = m_host->OpenDocument(NewLettersDocument);
    ASSERT_TRUE(second.HasValue()) << second.Error();
    m_host->Update();
    m_host->Render(second.Value(), CenterOf(Render::ReferenceScreen), m_list);
    const std::size_t drawing = m_store.Size();
    m_list.ClearCommands();

    m_host->Update();
    m_host->Render(first, CenterOf(Render::ReferenceScreen), m_list);
    m_host->Render(second.Value(), CenterOf(Render::ReferenceScreen), m_list);

    // The picture and one page of letters.
    EXPECT_EQ(m_store.Size(), 2u) << "while drawing there were " << drawing;
}

// Closing a window or resizing the screen before its list is drawn leaves no page behind either.
TEST_F(GuiHostTest, ClosingAndResizingBeforeTheListIsDrawnLeaveNoPage)
{
    const WindowId first = OpenAndDraw(PropiaDocument);
    const auto second = m_host->OpenDocument(NewLettersDocument);
    ASSERT_TRUE(second.HasValue()) << second.Error();
    m_host->Update();
    m_host->Render(second.Value(), CenterOf(Render::ReferenceScreen), m_list);

    m_host->Close(second.Value());
    m_host->Resize(FullHd);
    m_list.ClearCommands();
    m_host->Update();
    m_host->Render(first, CenterOf(FullHd), m_list);
    m_list.ClearCommands();
    m_host->Update();

    // The picture, and the pages of the two sizes of the letters that the font keeps.
    EXPECT_LE(m_store.Size(), 3u);
    m_host.reset();
    EXPECT_EQ(m_store.Size(), 0u);
}

// Saving the style sheet while playing: it reads "letra.ttf" again, from the folder of the document.
TEST_F(GuiHostTest, ASkinsStyleReloadedFindsItsLettersBesideIt)
{
    const WindowId window = OpenAndDraw(PropiaDocument);
    m_sink.levels.clear();

    const Core::Expected<void, std::string> reloaded = m_host->ReloadStyle(window);

    EXPECT_TRUE(reloaded.HasValue()) << (reloaded.HasValue() ? "" : reloaded.Error());
    const bool warned =
        std::ranges::any_of(m_sink.levels, [](Core::LogLevel level)
                            { return level == Core::LogLevel::Warning || level == Core::LogLevel::Error; });
    EXPECT_FALSE(warned);
}

// At 4K the Hud's unit is the ceiling, 2 at 100 % and 3 at 150 %, so the letters grow by half (ScreenLayout).
TEST_F(GuiHostTest, ASkinsLettersFollowTheScale)
{
    m_host->Resize(FourK);
    const WindowId window = OpenOn(PropiaDocument, HudOf(FourK));
    m_host->Update();
    m_host->Render(window, HudOf(FourK), m_list);
    const float atFullSize = LetterHeight();
    ASSERT_GT(atFullSize, 0.0f);
    ExpectLettersAreDrawnOneToOne();

    const Tests::ScopedInterfaceScale larger(150);
    m_host->Resize(FourK);
    m_host->Update();
    m_list.ClearCommands();
    m_host->Render(window, HudOf(FourK), m_list);

    EXPECT_NEAR(LetterHeight(), atFullSize * 1.5f, 1.0f);
    ExpectLettersAreDrawnOneToOne();
}

// pixeles.rml's zone `zona` and its picture: the login window's 329 × 245 pixels at (347, 348), in the area pixels of
// the new UI's canvas, whatever the screen draws them at.
constexpr GuiBox ZoneInPixels{.left = 347.0f, .top = 348.0f, .right = 676.0f, .bottom = 593.0f};
constexpr int ZoneLeft = 347;
constexpr float ZoneWidth = 329.0f;

Render::CanvasTransform SceneOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene);
}

// The area pixel the game's mouse is in when it is at a screen pixel: its whole pixel over the magnification
// (Ui::MouseInPixels).
int AreaPixelOf(const Render::CanvasTransform& canvas, int screenPixel)
{
    return static_cast<int>(
        std::floor((static_cast<float>(screenPixel) - static_cast<float>(canvas.offsetX)) / canvas.magnification));
}

// The first screen pixel column that is area pixel `area`.
int FirstScreenPixelOf(const Render::CanvasTransform& canvas, int area)
{
    int pixel = canvas.offsetX;
    while (AreaPixelOf(canvas, pixel) < area)
        ++pixel;
    return pixel;
}

class GuiHostPixelsTest : public GuiHostTest
{
protected:
    // pixeles.rml opened in area pixels on Grown(Scene) of `screen`, laid out there and updated.
    WindowId OpenInPixels(Core::PixelSize screen)
    {
        m_host->Resize(screen);
        auto window = m_host->Open("pixeles", m_pixeles, GuiUnits::AreaPixels);
        EXPECT_TRUE(window.HasValue()) << (window.HasValue() ? "" : window.Error());
        const WindowId id = window.HasValue() ? window.Value() : WindowId{};
        m_host->Place(id, SceneOf(screen));
        m_host->Update(id);
        return id;
    }
};

TEST_F(GuiHostPixelsTest, AnAreaPixelWindowLaysOutInItsCanvasPixels)
{
    const WindowId window = OpenInPixels(FullHd);
    const Render::CanvasTransform scene = SceneOf(FullHd);
    ASSERT_GT(scene.magnification, 1.0f);

    EXPECT_EQ(m_host->ZoneBox(window, "zona"), ZoneInPixels);

    // Its RmlUi box is that many pixels times the magnification on the screen.
    m_host->Render(window, scene, m_list);
    const float left = ZoneInPixels.left * scene.magnification;
    const float top = ZoneInPixels.top * scene.magnification;
    ExpectBounds(DrawnBounds(m_list), {left, top},
                 {left + ZoneWidth * scene.magnification, ZoneInPixels.bottom * scene.magnification}, PixelSnap);
}

TEST_F(GuiHostPixelsTest, AnAreaPixelZoneAnswersItsAreaPixel)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        const WindowId window = OpenInPixels(screen);
        const Render::CanvasTransform scene = SceneOf(screen);
        const int first = FirstScreenPixelOf(scene, ZoneLeft);
        const float row = static_cast<float>(scene.offsetY) + 500.0f * scene.magnification;
        ASSERT_EQ(AreaPixelOf(scene, first), ZoneLeft);
        ASSERT_EQ(AreaPixelOf(scene, first - 1), ZoneLeft - 1);

        static_cast<void>(m_host->MouseMove({static_cast<float>(first), row}));
        EXPECT_TRUE(m_host->InZone(window, "zona")) << screen.width;
        static_cast<void>(m_host->MouseMove({static_cast<float>(first - 1), row}));
        EXPECT_FALSE(m_host->InZone(window, "zona")) << screen.width;
        // The right edge: area pixel 675 is in, 676 is out.
        const int past = FirstScreenPixelOf(scene, static_cast<int>(ZoneInPixels.right));
        static_cast<void>(m_host->MouseMove({static_cast<float>(past - 1), row}));
        EXPECT_TRUE(m_host->InZone(window, "zona")) << screen.width;
        static_cast<void>(m_host->MouseMove({static_cast<float>(past), row}));
        EXPECT_FALSE(m_host->InZone(window, "zona")) << screen.width;
        m_host->Close(window);
    }
}

TEST_F(GuiHostPixelsTest, AreaPixelUnitsFollowAResize)
{
    const WindowId window = OpenInPixels(FullHd);
    ASSERT_EQ(m_host->ZoneBox(window, "zona"), ZoneInPixels);

    m_host->Resize({1600, 900});
    EXPECT_EQ(m_host->ZoneBox(window, "zona"), ZoneInPixels);
    EXPECT_EQ(m_host->CanvasOf(window), SceneOf({1600, 900}));

    const Tests::ScopedInterfaceScale larger(150);
    m_host->Resize({1600, 900});
    EXPECT_EQ(m_host->ZoneBox(window, "zona"), ZoneInPixels);
    EXPECT_EQ(m_host->CanvasOf(window), SceneOf({1600, 900}));

    // The mouse still finds area pixel 347 at the new magnification.
    const Render::CanvasTransform scene = SceneOf({1600, 900});
    const int first = FirstScreenPixelOf(scene, ZoneLeft);
    static_cast<void>(m_host->MouseMove({static_cast<float>(first), static_cast<float>(scene.offsetY) + 500.0f}));
    EXPECT_TRUE(m_host->InZone(window, "zona"));
    static_cast<void>(m_host->MouseMove({static_cast<float>(first - 1), static_cast<float>(scene.offsetY) + 500.0f}));
    EXPECT_FALSE(m_host->InZone(window, "zona"));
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
