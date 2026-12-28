#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Network/Packet.h"
#include "Player/ItemSetState.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/NotingTextDrawer.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/KeptViews.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/WindowPanels.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The tooltips' scenes (interface step 6, family 6, tooltips Task 1): a world with what the pieces that show a box of
// 0x5af090 read and write, a state of it, and what the piece drew and left (data/tooltips/). The box's own states are
// here; the items', the skills' and the helps' are each lane's.
namespace Client::Tests
{
// The fake letters with a bold font that is wider and taller than the rest, as the game's: a line measured with the
// font of the line before moves the box.
class TooltipLetters final : public Render::Text::IGlyphRasterizer
{
public:
    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return Of(font).Measure(font, text);
    }

    void DrawInk(Render::Text::FontKind font, std::string_view text, int firstColumn,
                 Render::Text::InkMask ink) const override
    {
        Of(font).DrawInk(font, text, firstColumn, ink);
    }

private:
    [[nodiscard]] const FakeGlyphRasterizer& Of(Render::Text::FontKind font) const
    {
        return font == Render::Text::FontKind::Bold ? m_bold : m_normal;
    }

    FakeGlyphRasterizer m_normal{6, 13};
    FakeGlyphRasterizer m_bold{7, 15};
};

// 0x5af090's arguments besides the lines (HudState::tooltip). The anchor changes no pixel: the fill copies it.
struct BoxCall
{
    std::int32_t x = 320;
    std::int32_t y = 100;
    std::int32_t count = 0;
    std::int32_t width = 0;
    std::int32_t mode = 2;
    bool framed = true;
};

// A HUD frame's world, its rand() and its 2D, fresh for each state, with the texts drawn into the batch by the fake
// letters (so that a text is a textured quad, named by its pixels). A state sets the world, the context and the canvas.
struct TooltipScene
{
    static constexpr std::uint32_t Seed = 0x3c5e7a91u;

    explicit TooltipScene(Core::PixelSize screen)
    {
        sprites.Begin(screen);
        // Every caller of the box hands it over Opaque, and each box leaves it so.
        sprites.SetBlend(Render::BlendMode::Opaque);
        context.send = [this](const Protocol::Outgoing& outgoing)
        {
            std::string hex;
            for (const std::byte value : outgoing.packet.Bytes())
                hex += std::format("{:02x}", std::to_integer<unsigned>(value));
            packets.push_back(std::move(hex));
        };
    }

    TooltipScene(const TooltipScene&) = delete;
    TooltipScene& operator=(const TooltipScene&) = delete;
    TooltipScene(TooltipScene&&) = delete;
    TooltipScene& operator=(TooltipScene&&) = delete;
    ~TooltipScene() = default;

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    TooltipLetters letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer cacheText{cache, sprites, log};
    NotingTextDrawer text{cacheText};
    std::vector<std::string> packets;
    Ui::GameHudContext context = HudContextOf(world, random, sound, sprites, text);
    // The canvas the piece's caller set and the interface's size.
    Render::Canvas canvas = Render::Canvas::Hud;
    int interfacePercent = 100;
    BoxCall box{};
    // Called where a letter's portrait asks for its icon (support/HelpScenes.h's PortraitStage).
    std::function<void()> portraitIcon;
};

// What a piece left besides its quads, in one line: the DC, 0x77f31b8's pair, the flags the tooltips write, the next
// line and its halves, the access counts, the rand(), the packets and each drawn text's bytes, in draw order.
inline std::string AfterLine(const TooltipScene& scene)
{
    const Kernel::HudState& hud = scene.world.Hud();
    const Player::ItemSetState& sets = scene.world.ItemSets();
    std::string skills;
    for (std::size_t skill = 0; skill < scene.world.SkillDepths().size(); ++skill)
    {
        if (scene.world.SkillDepths()[skill] != 0)
            skills += std::format("{}:{};", skill, scene.world.SkillDepths()[skill]);
    }
    std::string packets;
    for (const std::string& packet : scene.packets)
        packets += packet + ";";
    return std::format("font={} text={:08x} background={:08x} measure={}x{} durability={} repair={} overlay={} "
                       "sets={},{},{} next={} halves={} own={} skills={} cells={},{} rand={:08x} sent={} texts={}",
                       static_cast<int>(hud.dcFont), Render::BitsOf(hud.textColors.text),
                       Render::BitsOf(hud.textColors.background), hud.arrowsTextWidth, hud.arrowsTextHeight,
                       hud.durabilityWarning, scene.world.Panels().repairMode, scene.world.Panels().overlayMode,
                       sets.byte9304, sets.byte9305, sets.byte9306, hud.tooltip.next, hud.tooltip.halves,
                       scene.world.OwnRecordDepth(), skills.empty() ? "-" : skills, scene.world.Hero().cellXAccesses,
                       scene.world.Hero().cellYAccesses, scene.random.State(), packets.empty() ? "-" : packets,
                       scene.text.Drawn());
}

// A colour no box leaves, so that a hand-off compared after a box shows that the box set its own.
inline void Tint(TooltipScene& scene)
{
    scene.sprites.SetColor(Render::Color{.red = 0.25f, .green = 0.5f, .blue = 0.75f, .alpha = 0.5f});
}

struct TooltipState
{
    std::string_view name;
    std::string_view sameAs;                    // the state it repeats on purpose, or empty
    std::function<void(TooltipScene&)> prepare; // the world, before the stage
    std::function<void(TooltipScene&)> draw;    // the stage's function that shows the box
};

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> TooltipScreens{{{1024, 768}, {1920, 1080}}};

struct TooltipDrawn
{
    RecordedCase quads;
    std::string after; // the state, the screen and AfterLine
    std::string cache; // the text cache's entries and used slots
};

// `state` on `screen`: prepared, then drawn by `draw` on the scene's canvas and interface size.
inline TooltipDrawn DrawnTooltip(const TooltipState& state, Core::PixelSize screen,
                                 const std::function<void(TooltipScene&)>& draw)
{
    TooltipScene scene(screen);
    state.prepare(scene);
    const ScopedInterfaceScale scale(scene.interfacePercent);
    {
        const Ui::HudCanvasScope canvas(scene.context, scene.canvas);
        draw(scene);
    }
    TooltipDrawn result;
    result.quads = RecordedCase{.name = std::string(state.name),
                                .screen = screen,
                                .vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                                       { return InventoryTextureName(scene.store, slot); }),
                                .handOff = HandOffOf(scene.sprites)};
    result.after = std::format("{} {}x{} {}", state.name, screen.width, screen.height, AfterLine(scene));
    result.cache = std::format("cache={} slots={}", scene.cache.Size(), scene.cache.UsedSlots());
    return result;
}

inline TooltipDrawn DrawnTooltip(const TooltipState& state, Core::PixelSize screen)
{
    return DrawnTooltip(state, screen, state.draw);
}

// The recorded case of `state` on `screen`; an empty one, failing the test, without it.
inline const RecordedCase& CaseOf(const std::vector<RecordedCase>& recorded, std::string_view state,
                                  Core::PixelSize screen)
{
    static const RecordedCase None{};
    for (const RecordedCase& one : recorded)
    {
        if (one.name == state && one.screen == screen)
            return one;
    }
    ADD_FAILURE() << "no recorded case " << state << " at " << screen.width;
    return None;
}

// True when `one` and `other` were recorded with the same vertices on both screens.
inline bool DrawnAlike(const std::vector<RecordedCase>& recorded, std::string_view one, std::string_view other)
{
    for (const Core::PixelSize screen : TooltipScreens)
    {
        if (CaseOf(recorded, one, screen).vertices != CaseOf(recorded, other, screen).vertices)
            return false;
    }
    return true;
}

// ------------------------------------------------------------------------------------------------------------------
// The box's states

struct BoxLine
{
    std::string text;
    std::int32_t color = 0;
    std::int32_t bold = 0;
};

// The lines in HudState::tooltip, all of them counted.
inline void PutLines(TooltipScene& scene, const std::vector<BoxLine>& lines)
{
    Tooltips::TooltipLines& tooltip = scene.world.Hud().tooltip;
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        tooltip.text[i] = lines[i].text;
        tooltip.colors[i] = lines[i].color;
        tooltip.bold[i] = lines[i].bold;
    }
    scene.box.count = static_cast<std::int32_t>(lines.size());
}

// Lines of different lengths, so that the three modes differ.
inline std::vector<BoxLine> PlainLines()
{
    return {{"Kris +7", Tooltips::TooltipGold, 1},
            {"one handed damage: 6 ~ 11", Tooltips::TooltipWhite, 0},
            {"durability: [18/20]", Tooltips::TooltipOption, 0},
            {"x", Tooltips::TooltipMissing, 0}};
}

// The stage as most real frames reach it: the last piece's bold font in the DC, which measures a box's top, or the
// last tooltip's bolds in the lines, which the rows no builder writes keep.
inline void EnterInBold(TooltipScene& scene)
{
    scene.world.Hud().dcFont = Render::Text::FontKind::Bold;
}

inline void LeaveOldBolds(TooltipScene& scene)
{
    scene.world.Hud().tooltip.bold.fill(1);
}

// The state's box, put as a caller of 0x5af090 puts it.
inline void TheBox(TooltipScene& scene)
{
    const BoxCall& box = scene.box;
    const auto put = PutBox(scene.context, box.x, box.y, box.count, box.width, box.mode, box.framed);
    EXPECT_TRUE(put.HasValue()) << put.Error();
}

inline TooltipState BoxState(std::string_view name, std::function<void(TooltipScene&)> prepare)
{
    return TooltipState{.name = name, .sameAs = {}, .prepare = std::move(prepare), .draw = TheBox};
}

inline TooltipState ModeState(std::string_view name, std::int32_t mode, bool framed)
{
    return BoxState(name,
                    [mode, framed](TooltipScene& scene)
                    {
                        PutLines(scene, PlainLines());
                        scene.box.mode = mode;
                        scene.box.framed = framed;
                    });
}

// A box at `x` on `canvas`, past one of the screen's edges.
inline TooltipState EdgeState(std::string_view name, std::int32_t x, Render::Canvas canvas)
{
    return BoxState(name,
                    [x, canvas](TooltipScene& scene)
                    {
                        PutLines(scene, PlainLines());
                        scene.box.x = x;
                        scene.canvas = canvas;
                    });
}

inline void TheElevenColours(TooltipScene& scene)
{
    std::vector<BoxLine> lines;
    for (std::int32_t color = 0; color <= Tooltips::TooltipOff; ++color)
        lines.push_back({std::format("color {}", color), color, color % 2});
    PutLines(scene, lines);
}

inline void TheHalfRows(TooltipScene& scene)
{
    PutLines(scene, {{"\n"},
                     {"above the gaps", 0, 1},
                     {"\n"},
                     {"\n"},
                     {"between the gaps", Tooltips::TooltipOption},
                     {" "},
                     {"\n"},
                     {"under them", Tooltips::TooltipExcellent},
                     {" "},
                     {"the last", Tooltips::TooltipNote, 1}});
}

// Lines past the count, longer than the drawn ones, bold and on a background: the leftovers of the last tooltip.
inline void TheLinesPastTheCount(TooltipScene& scene)
{
    std::vector<BoxLine> lines = PlainLines();
    lines.push_back({"a leftover line, longer than any drawn one", Tooltips::TooltipNote, 1});
    lines.push_back({"and another leftover, as long as the first", Tooltips::TooltipSetPiece, 1});
    PutLines(scene, lines);
    scene.box.count = static_cast<std::int32_t>(PlainLines().size());
}

// Gap rows with the bold and the colour an older tooltip left, the last one of the other font than the text above.
inline void TheGapsWithLeftovers(TooltipScene& scene)
{
    PutLines(scene, {{"the first", Tooltips::TooltipOption, 0},
                     {"\n", Tooltips::TooltipNote, 1},
                     {" ", Tooltips::TooltipWarning, 1},
                     {"on a background", Tooltips::TooltipHeroRow, 0},
                     {"\n", Tooltips::TooltipMissing, 1}});
}

// No line at all, over an old bold, from a font the box never sets: it stays in the DC.
inline void TheEmptyFirstLine(TooltipScene& scene)
{
    scene.world.Hud().dcFont = Render::Text::FontKind::BigBold;
    PutLines(scene, {{"", Tooltips::TooltipMissing, 1}, {"not reached"}});
}

inline std::vector<TooltipState> BoxStates()
{
    using Render::Canvas;
    std::vector<TooltipState> states{
        ModeState("izquierda", 1, true),
        ModeState("centro", 2, true),
        ModeState("derecha", 3, true),
        ModeState("izquierda-sin-marco", 1, false),
        ModeState("centro-sin-marco", 2, false),
        ModeState("derecha-sin-marco", 3, false),
        BoxState("todos-los-colores", TheElevenColours),
        BoxState("saltos", TheHalfRows),
        BoxState("vacio-al-principio",
                 [](TooltipScene& scene) { PutLines(scene, {{""}, {"not reached", Tooltips::TooltipMissing}}); }),
        BoxState("vacio-al-medio", [](TooltipScene& scene)
                 { PutLines(scene, {{"the first"}, {""}, {"not reached, and longer than the first"}}); }),
        EdgeState("borde-izquierdo-hud", 2, Canvas::Hud),
        EdgeState("borde-izquierdo-left", 2, Canvas::Left),
        EdgeState("borde-izquierdo-right", 2, Canvas::Right),
        EdgeState("borde-derecho-hud", 639, Canvas::Hud),
        EdgeState("borde-derecho-left", 639, Canvas::Left),
        EdgeState("borde-derecho-right", 639, Canvas::Right),
        BoxState("ancho-fijo",
                 [](TooltipScene& scene)
                 {
                     PutLines(scene, {{"a set", Tooltips::TooltipGold, 1}, {"Strength +10", Tooltips::TooltipOption}});
                     scene.box.width = 0x78;
                 }),
        BoxState("arriba-negativo",
                 [](TooltipScene& scene)
                 {
                     PutLines(scene, PlainLines());
                     scene.box.y = -40;
                 }),
        BoxState("mas-alto-que-la-pantalla",
                 [](TooltipScene& scene)
                 {
                     std::vector<BoxLine> lines;
                     for (std::size_t i = 0; i < Tooltips::TooltipLineCount; ++i)
                         lines.push_back({std::format("line {}", i), static_cast<std::int32_t>(i % 5), 0});
                     PutLines(scene, lines);
                     scene.box.y = 400;
                 }),
        // Windows-1252, with a byte the code page does not define (0x81).
        BoxState("acentos",
                 [](TooltipScene& scene)
                 {
                     PutLines(scene, {{"Da\xf1o m\xe1gico \x80 \x99", Tooltips::TooltipOption},
                                      {"Mascota \x81n", Tooltips::TooltipExcellent, 1},
                                      {"\xbfOpci\xf3n\?", Tooltips::TooltipWhite}});
                 }),
        BoxState("renglon-de-99", [](TooltipScene& scene)
                 { PutLines(scene, {{std::string(Tooltips::TooltipLineBytes - 1, 'W')}, {"under it"}}); }),
        BoxState("al-75",
                 [](TooltipScene& scene)
                 {
                     PutLines(scene, PlainLines());
                     scene.interfacePercent = 75;
                 }),
        BoxState("al-150",
                 [](TooltipScene& scene)
                 {
                     PutLines(scene, PlainLines());
                     scene.interfacePercent = 150;
                 }),
        // Drawn right, the leftovers leave no trace.
        TooltipState{.name = "renglones-de-mas", .sameAs = "centro", .prepare = TheLinesPastTheCount, .draw = TheBox},
        BoxState("huecos-con-restos", TheGapsWithLeftovers),
        BoxState("vacio-con-restos", TheEmptyFirstLine),
    };
    return states;
}
} // namespace Client::Tests
