#include "Gui/BarWindows.h"

#include "Assets/TextureSets.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Hud/BarDrawing.h"
#include "Hud/BarView.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "support/BarDocuments.h"
#include "support/BarScenes.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingSink.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's bar documents against the ported drawing (bar Task 5): each layer, shown a view of the HUD's frame and
// drawn, gives the quads Hud::BarDrawing gives for it, with the colors, the art and the blends.
namespace Client::GameGui
{
namespace
{
using Hud::BarLayer;
using Tests::BarScene;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

// A state of the bar: what it sets on the scene's world, and where the mouse is.
struct BarState
{
    std::string_view name;
    void (*setUp)(BarScene& scene) = nullptr;
    Ui::Point mouse{};
};

void AsTheWorldEnters(BarScene& /*scene*/) {}

// The busy state with a command skill as the hero's (the raven's second order, its number 2).
void TheListAndACommandSkill(BarScene& scene)
{
    Tests::TheBusyState(scene);
    scene.world.Hero().skillIndex = 0x79;
}

// The default; Task 4's busy state; each help in turn, the mouse inside its rectangle; the list of 25 with tinted
// skills, a command one (0x4c) and the raven, and a command skill as the hero's; no dragons, with the other three
// buttons pressed; the orbs of a maximum of 0 (NaN).
constexpr std::array<BarState, 14> BarStates{{
    {"default", AsTheWorldEnters},
    {"busy", Tests::TheBusyState},
    {"experience help", Tests::TheBusyBarWithItsSkill, {219, 439}},
    {"ag help", Tests::TheBusyBarWithItsSkill, {565, 472}},
    {"life help", Tests::TheBusyBarWithItsSkill, {97, 432}},
    {"mana help", Tests::TheBusyBarWithItsSkill, {541, 479}},
    {"party help", Tests::TheBusyBarWithItsSkill, {348, 452}},
    {"character help", Tests::TheBusyBarWithItsSkill, {402, 475}},
    {"inventory help", Tests::TheBusyBarWithItsSkill, {410, 460}},
    {"commands help", Tests::TheBusyBarWithItsSkill, {58, 453}},
    {"guild help", Tests::TheBusyBarWithItsSkill, {582, 459}},
    {"list", TheListAndACommandSkill},
    {"no dragons", Tests::TheOtherButtonsPressed},
    {"empty orbs", Tests::EmptyOrbs},
}};

// How many helps the view shows: a help state's last layer shows its one.
std::ptrdiff_t HelpsShown(const Hud::BarView& view)
{
    const std::array<const Hud::BarHelp*, 9> helps{&view.experienceHelp, &view.agHelp,       &view.life.help,
                                                   &view.mana.help,      &view.partyHelp,    &view.characterHelp,
                                                   &view.inventoryHelp,  &view.commandsHelp, &view.guildHelp};
    return std::ranges::count_if(helps, [](const Hud::BarHelp* help) { return help->shown; });
}

// A layer at its point of the HUD's frame: the view, and the batch as the frame left it there (its color, blend,
// alpha test and texture, which the ported drawing starts from).
struct LayerAtItsPoint
{
    BarLayer layer = BarLayer::Fondo;
    Hud::BarView view;
    Render::SpriteBatch batch;
};

// A drawn vertex: where it lands (y from the top) and its UV as bits, its color in straight bytes, what draws it (the
// art's file, a text's pixels or nothing) and its blend.
struct DrawnVertex
{
    std::array<std::uint32_t, 4> bits{};
    std::uint32_t color = 0;
    std::string texture;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;

    friend bool operator==(const DrawnVertex&, const DrawnVertex&) = default;
};

void PrintTo(const DrawnVertex& vertex, std::ostream* out)
{
    const auto [x, y, u, v] = vertex.bits;
    *out << std::format("({:.9g}, {:.9g}) uv ({:.9g}, {:.9g}) color {:08x} {} blend {}", std::bit_cast<float>(x),
                        std::bit_cast<float>(y), std::bit_cast<float>(u), std::bit_cast<float>(v), vertex.color,
                        vertex.texture.empty() ? "untextured" : vertex.texture, static_cast<int>(vertex.blend));
}

// The bar's art in the game's slots, as the ported drawing names it.
std::map<std::uint16_t, std::string_view> BarArtSlots()
{
    constexpr std::array<std::uint16_t, 17> Slots{0x01, 0xe6, 0xe7, 0xe8,  0xe9,  0xea,  0xeb,  0xec, 0xed,
                                                  0xee, 0xf7, 0xfa, 0x101, 0x65c, 0x12a, 0x12b, 0x12c};
    std::map<std::uint16_t, std::string_view> art;
    for (const auto& sets : {std::span<const Data::Textures::TextureSetEntry>(Assets::DamageTextureSet),
                             std::span<const Data::Textures::TextureSetEntry>(Assets::HudTextureSet)})
    {
        for (const Data::Textures::TextureSetEntry& entry : sets)
        {
            if (std::ranges::find(Slots, entry.slot) != Slots.end())
                art.emplace(entry.slot, entry.path);
        }
    }
    return art;
}

std::string TextNamed(const Tests::FakeTextureStore& store, Render::TextureSlot slot)
{
    const std::optional<Data::Textures::LoadedTexture> text = store.Find(slot);
    if (!text.has_value())
        return "a text not in the store";
    return std::format("text {:016x}", Tests::Fnv1a64(std::as_bytes(std::span(text->texture.pixels))));
}

bool InRange(Render::TextureSlot slot, Render::TextureSlot first, std::size_t count)
{
    return slot.value >= first.value && slot.value < first.value + count;
}

bool SameTexture(const Data::Textures::Texture& a, const Data::Textures::Texture& b)
{
    return a.width == b.width && a.height == b.height && a.textureWidth == b.textureWidth &&
           a.textureHeight == b.textureHeight && a.format == b.format && a.pixels == b.pixels;
}

std::uint32_t StraightBytes(const Render::Color& color)
{
    constexpr float MaxByte = 255.0f;
    const auto byte = [](float channel) { return static_cast<std::uint32_t>(std::lround(channel * MaxByte)); };
    return byte(color.red) | byte(color.green) << 8 | byte(color.blue) << 16 | byte(color.alpha) << 24;
}

// The GUI blend that draws a ported command: its blend, and for Alpha whether its alpha test is on.
Render::GuiBlend GuiBlendOf(const Render::DrawCommand& command)
{
    switch (command.blend)
    {
    case Render::BlendMode::Alpha:
        return command.alphaTest ? Render::GuiBlend::Alpha : Render::GuiBlend::AlphaNoTest;
    case Render::BlendMode::Additive:
        return Render::GuiBlend::Additive;
    case Render::BlendMode::Opaque:
        return Render::GuiBlend::Opaque;
    }
    return Render::GuiBlend::Premultiplied;
}

class Season1BarTest : public Tests::BarSceneTest
{
protected:
    void SetUp() override
    {
        BarSceneTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        const std::map<std::uint16_t, std::string_view> slots = BarArtSlots();
        std::vector<Data::Textures::TextureSetEntry> entries;
        for (const auto& [slot, path] : slots)
            entries.push_back(Data::Textures::TextureSetEntry{.path = path, .slot = slot});
        auto loaded = Data::Textures::LoadTextureSet(m_dataRoot, entries);
        ASSERT_TRUE(loaded.HasValue()) << Data::Textures::Describe(loaded.Error());
        m_art = std::move(loaded).Value();
        m_artSlots = slots;
    }

    // The layers of a HUD frame in `state`, at their four points.
    std::vector<LayerAtItsPoint> LayersOf(const BarState& state)
    {
        auto scene = NewScene(Xga);
        state.setUp(*scene);
        scene->mouse = state.mouse;
        std::vector<LayerAtItsPoint> layers;
        const Tests::OriginalBarPorts original(scene->mouse);
        const Hud::BarPorts ports{.inZone = original.Ports()->inZone,
                                  .show = [&layers, &scene](BarLayer layer, const Hud::BarView& view)
                                  { layers.push_back({.layer = layer, .view = view, .batch = scene->sprites}); }};
        const auto drawn = Hud(*scene, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return layers;
    }

    // What the ported drawing makes of the layer on `screen`'s Hud canvas, from the batch's state at its point.
    [[nodiscard]] Render::SpriteBatch Ported(const LayerAtItsPoint& at, Core::PixelSize screen)
    {
        Render::SpriteBatch batch = at.batch;
        batch.Begin(screen);
        batch.SetCanvas(Tests::HudOf(screen));
        Render::Frame::TextCacheDrawer text(m_texts, batch, m_log);
        switch (at.layer)
        {
        case BarLayer::Fondo:
            Hud::DrawTheBottomBar(at.view, batch);
            break;
        case BarLayer::Medidores:
            Hud::DrawTheMeters(at.view, batch, text);
            break;
        case BarLayer::Barra:
            Hud::DrawTheBarUnderTheIcons(at.view, batch, text);
            break;
        case BarLayer::Frente:
            Hud::DrawTheBarOverTheIcons(at.view, batch, text);
            break;
        }
        return batch;
    }

    [[nodiscard]] std::string PortedTexture(std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return {};
        if (InRange(*slot, Render::FirstTextTextureSlot, Render::TextTextureSlotCount))
            return TextNamed(m_textStore, *slot);
        const auto found = m_artSlots.find(slot->value);
        return found != m_artSlots.end() ? std::string(found->second) : std::format("slot {}", slot->value);
    }

    [[nodiscard]] std::vector<DrawnVertex> PortedVertices(const Render::SpriteBatch& batch) const
    {
        const auto height = static_cast<float>(batch.PixelScreen().height);
        std::vector<DrawnVertex> drawn;
        for (const Render::DrawCommand& command : batch.Commands())
        {
            for (const Render::SpriteVertex& vertex :
                 batch.Vertices().subspan(command.firstVertex, command.vertexCount))
            {
                drawn.push_back({.bits = {Math::Bits(vertex.x), Math::Bits(height - vertex.y), Math::Bits(vertex.u),
                                          Math::Bits(vertex.v)},
                                 .color = StraightBytes(vertex.color),
                                 .texture = PortedTexture(command.texture),
                                 .blend = GuiBlendOf(command)});
            }
        }
        return drawn;
    }

    // The file of the art the host uploaded to a GUI slot, found by its texels; a text by its pixels.
    [[nodiscard]] std::string GuiTexture(const Tests::FakeTextureStore& store,
                                         std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return {};
        if (InRange(*slot, Render::FirstGuiTextTextureSlot,
                    Render::GuiTextTextureSlotCount + Render::GuiStraightTextTextureSlotCount))
            return TextNamed(store, *slot);
        const std::optional<Data::Textures::LoadedTexture> uploaded = store.Find(*slot);
        if (!uploaded.has_value())
            return std::format("GUI slot {} not in the store", slot->value);
        for (const Data::Textures::LoadedTexture& art : m_art)
        {
            if (SameTexture(art.texture, uploaded->texture))
                return std::string(m_artSlots.at(art.slot));
        }
        return std::format("GUI slot {}, none of the bar's art", slot->value);
    }

    [[nodiscard]] std::vector<DrawnVertex> GuiVertices(const Tests::BarDocuments& documents) const
    {
        std::vector<DrawnVertex> drawn;
        for (const Render::GuiDrawCommand& command : documents.list.Commands())
        {
            const auto vertices = documents.list.Vertices(command.mesh);
            const std::string texture = GuiTexture(documents.store, command.texture);
            for (const std::uint32_t index : documents.list.Indices(command.mesh))
            {
                const Render::GuiVertex& vertex = vertices[index];
                const glm::vec2 position = vertex.position + command.translation;
                drawn.push_back({.bits = {Math::Bits(position.x), Math::Bits(position.y), Math::Bits(vertex.uv.x),
                                          Math::Bits(vertex.uv.y)},
                                 .color = vertex.premultipliedRgba,
                                 .texture = texture,
                                 .blend = command.blend});
            }
        }
        return drawn;
    }

    // Each layer of each state, shown and drawn by the documents on `screen`, against the ported drawing.
    void ExpectTheBarOn(Core::PixelSize screen)
    {
        Tests::BarDocuments documents(screen);
        ASSERT_NE(documents.windows, nullptr);
        const Render::CanvasTransform hud = Tests::HudOf(screen);
        for (const BarState& state : BarStates)
        {
            const std::vector<LayerAtItsPoint> layers = LayersOf(state);
            ASSERT_EQ(layers.size(), 4U) << state.name;
            EXPECT_EQ(HelpsShown(layers.back().view), state.mouse == Ui::Point{} ? 0 : 1) << state.name;
            for (const LayerAtItsPoint& at : layers)
            {
                SCOPED_TRACE(std::format("{} × {}, {}, layer {}", screen.width, screen.height, state.name,
                                         static_cast<int>(at.layer)));
                documents.windows->Show(at.layer, at.view, hud);
                documents.list.ClearCommands();
                documents.windows->Draw(at.layer, hud, documents.list);
                const std::vector<DrawnVertex> ported = PortedVertices(Ported(at, screen));
                // Every layer draws: the bar's pieces, the AG's number, the orbs and the numbers.
                EXPECT_FALSE(ported.empty());
                ExpectTheSameVertices(GuiVertices(documents), ported);
            }
        }
        ExpectNoWarning(documents.sink);
    }

    static void ExpectNoWarning(const Tests::RecordingSink& sink)
    {
        const auto warning = std::ranges::find(sink.levels, Core::LogLevel::Warning);
        if (warning == sink.levels.end())
            return;
        ADD_FAILURE() << std::ranges::count(sink.levels, Core::LogLevel::Warning) << " warnings, the first: "
                      << sink.lines[static_cast<std::size_t>(warning - sink.levels.begin())];
    }

    static void ExpectTheSameVertices(const std::vector<DrawnVertex>& drawn, const std::vector<DrawnVertex>& ported)
    {
        const auto [first, other] = std::ranges::mismatch(drawn, ported);
        if (first == drawn.end() && other == ported.end())
            return;
        const auto at = static_cast<std::size_t>(first - drawn.begin());
        ADD_FAILURE() << std::format("{} vertices drawn, {} ported; the first that differs is {}:\n  drawn  ",
                                     drawn.size(), ported.size(), at)
                      << (first != drawn.end() ? ::testing::PrintToString(*first) : std::string("none"))
                      << "\n  ported "
                      << (other != ported.end() ? ::testing::PrintToString(*other) : std::string("none"));
    }

    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    // The ported texts' cache, with the documents' letters.
    Tests::FakeGlyphRasterizer m_letters;
    Tests::FakeTextureStore m_textStore;
    Render::Text::TextCache m_texts{m_letters, m_textStore};
    std::vector<Data::Textures::LoadedTexture> m_art;
    std::map<std::uint16_t, std::string_view> m_artSlots;
};

// The four layers of six states (the helps one at a time) at both sizes: the same vertices, colors, art and blends
// as the ported drawing, which starts from the batch as the HUD's frame leaves it at each layer's point.
TEST_F(Season1BarTest, EachLayerDrawsAsThePortedBar)
{
    ExpectTheBarOn(Xga);
    ExpectTheBarOn(FullHd);
}
} // namespace
} // namespace Client::GameGui
