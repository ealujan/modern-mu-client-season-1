#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/SkinFiles.h"
#include "Gui/TooltipWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/TextureSlot.h"
#include "Tooltips/TooltipBox.h"
#include "Ui/GameHudContext.h"
#include "Ui/TooltipView.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/SkinDocuments.h"
#include "support/TemporaryFolder.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The four tooltips' season1 documents on one host, the port that shows and draws a box into the host's list, and the
// pixel fixture that compares them with a recorded ported drawing (tooltips Task 6; Tasks 3, 5 and 8 use them).
namespace Client::Tests
{
// TooltipScenes.h's letters, so that the documents' texts are the recorded ones.
inline Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
TooltipLettersFor(const Render::ScreenLayout& /*layout*/)
{
    return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<TooltipLetters>());
}

inline constexpr std::array<GameGui::TooltipDocument, 4> AllTooltipDocuments{
    GameGui::TooltipDocument::Item, GameGui::TooltipDocument::Skill, GameGui::TooltipDocument::Set,
    GameGui::TooltipDocument::Helps};

// A source whose box `document` draws.
inline Ui::TooltipSource SourceOn(GameGui::TooltipDocument document)
{
    constexpr std::array<Ui::TooltipSource, 4> Sources{Ui::TooltipSource::Item, Ui::TooltipSource::Skill,
                                                       Ui::TooltipSource::SetWindow, Ui::TooltipSource::FunctionHelp};
    return Sources.at(static_cast<std::size_t>(document));
}

// The vertices of the documents' list, each texture named by its pixels, as the recording names its texts.
inline std::vector<DrawnVertex> TooltipVertices(const Render::GuiDrawList& list, const FakeTextureStore& store)
{
    return VerticesOf(list,
                      [&store](std::optional<Render::TextureSlot> slot) -> std::string
                      {
                          if (!slot.has_value())
                              return {};
                          const std::optional<Data::Textures::LoadedTexture> text = store.Find(*slot);
                          if (!text.has_value())
                              return "a text not in the store";
                          return std::format("text {:016x}", Fnv1a64(std::as_bytes(std::span(text->texture.pixels))));
                      });
}

struct TooltipHost
{
    explicit TooltipHost(Core::PixelSize screen, std::span<const GameGui::TooltipDocument> open = AllTooltipDocuments,
                         const Gui::ISkinFiles* files = nullptr, const std::string& skin = "season1")
        : documents(screen, TooltipLettersFor, files, skin)
    {
        if (documents.host == nullptr)
            return;
        auto opened = GameGui::TooltipWindows::Open(*documents.host, open);
        if (!opened.HasValue())
        {
            ADD_FAILURE() << opened.Error();
            return;
        }
        windows = std::move(opened).Value();
    }

    // The port the scene's HUD gets: the box shown and drawn into the list, which is then collected into `drawn` and
    // left for the next, as the scene's port flushes it: the list holds the last box.
    Ui::TooltipPorts ports{.show = [this](const Ui::TooltipView& view, const Render::CanvasTransform& canvas)
                           {
                               if (windows == nullptr || !windows->Show(view, canvas))
                                   return false;
                               documents.list.ClearCommands();
                               windows->Draw(view.source, canvas, documents.list);
                               // Copied now: the document's next show releases these meshes.
                               const std::vector<GuiPiece> shown = PiecesOf(documents.list);
                               pieces.insert(pieces.end(), shown.begin(), shown.end());
                               const std::vector<DrawnVertex> box = TooltipVertices(documents.list, documents.store);
                               drawn.insert(drawn.end(), box.begin(), box.end());
                               return true;
                           }};
    SkinDocuments documents;
    std::unique_ptr<GameGui::TooltipWindows> windows;
    std::vector<DrawnVertex> drawn{}; // every box the port took since it was last emptied
    std::vector<GuiPiece> pieces{};   // and their GUI commands
};

// A box state's lines, put by 0x5af090's replacement as the box of `source`.
inline std::function<void(TooltipScene&)> PutTheBoxOf(Ui::TooltipSource source)
{
    return [source](TooltipScene& scene)
    {
        const BoxCall& box = scene.box;
        const auto put = Tooltips::PutTheTooltip(scene.context, {.source = source,
                                                                 .x = box.x,
                                                                 .y = box.y,
                                                                 .count = box.count,
                                                                 .width = box.width,
                                                                 .mode = box.mode,
                                                                 .framed = box.framed,
                                                                 .anchor = {}});
        EXPECT_TRUE(put.HasValue()) << put.Error();
    };
}

// `state` on `screen` with `host`'s port: the box is the documents', and nothing is left in the sprites.
inline std::vector<DrawnVertex> DrawnByTheDocuments(TooltipHost& host, const TooltipState& state,
                                                    Core::PixelSize screen,
                                                    const std::function<void(TooltipScene&)>& draw)
{
    host.documents.list.ClearCommands();
    host.drawn.clear();
    host.pieces.clear();
    const TooltipDrawn drawn = DrawnTooltip(state, screen,
                                            [&host, &draw](TooltipScene& scene)
                                            {
                                                scene.context.tooltips = &host.ports;
                                                draw(scene);
                                            });
    EXPECT_TRUE(drawn.quads.vertices.empty()) << "the ported drawing drew the box";
    return host.drawn;
}

// The documents draw the recorded ported boxes, pixel for pixel: the recorded quads go through SpriteBatch on one
// frame and the documents through the GUI on another, over an opaque colour (over black a black frame would not be
// seen), on OpenGL and on SDL GPU.
class TooltipPixels : public ::testing::Test
{
protected:
    // Each of `states`, its box put by `draw`, against its case of `ported` on `screen`.
    void ExpectTheSamePixels(Core::PixelSize screen, std::span<const TooltipState> states,
                             const std::vector<RecordedCase>& ported, const std::function<void(TooltipScene&)>& draw)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const TooltipState& state : states)
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const auto recorded = std::ranges::find_if(ported, [&](const RecordedCase& one)
                                                       { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(recorded, ported.end());
            static_cast<void>(DrawnByTheDocuments(host, state, screen, draw));
            ExpectTheSameFrames(targets, host, *recorded);
        }
        targets.Close();
    }

private:
    static Render::Color ColorIn(const std::array<std::uint32_t, 4>& bits)
    {
        return Render::Color{.red = std::bit_cast<float>(bits[0]),
                             .green = std::bit_cast<float>(bits[1]),
                             .blue = std::bit_cast<float>(bits[2]),
                             .alpha = std::bit_cast<float>(bits[3])};
    }

    static Render::QuadCorner CornerIn(const DrawnVertex& vertex)
    {
        return Render::QuadCorner{.x = std::bit_cast<float>(vertex.bits[0]),
                                  .y = std::bit_cast<float>(vertex.bits[1]),
                                  .u = std::bit_cast<float>(vertex.bits[2]),
                                  .v = std::bit_cast<float>(vertex.bits[3])};
    }

    // The blends a tooltip's quads have.
    static void SetBlendOf(Render::SpriteBatch& sprites, Render::GuiBlend blend)
    {
        if (blend == Render::GuiBlend::AlphaNoTest)
            sprites.SetBlendWithoutAlphaTest();
        else if (blend == Render::GuiBlend::Alpha)
            sprites.SetBlend(Render::BlendMode::Alpha);
        else
            ADD_FAILURE() << "a blend the box has not";
    }

    // An opaque colour over the whole screen, under both pictures.
    static void DrawTheGround(Render::SpriteBatch& sprites, Core::PixelSize screen)
    {
        const auto width = static_cast<float>(screen.width);
        const auto height = static_cast<float>(screen.height);
        const Render::Color color{.red = 0.75f, .green = 0.5f, .blue = 0.25f, .alpha = 1.0f};
        sprites.SetBlend(Render::BlendMode::Opaque);
        sprites.Append({Render::QuadCorner{.x = 0.0f, .y = 0.0f, .u = 0.0f, .v = 0.0f},
                        Render::QuadCorner{.x = 0.0f, .y = height, .u = 0.0f, .v = 0.0f},
                        Render::QuadCorner{.x = width, .y = height, .u = 0.0f, .v = 0.0f},
                        Render::QuadCorner{.x = width, .y = 0.0f, .u = 0.0f, .v = 0.0f}},
                       {color, color, color, color}, std::nullopt);
    }

    // Whether a letter of the box is on the screen: The recorded y
    // grows upwards from the screen's bottom.
    static bool ShowsLetters(const RecordedCase& ported)
    {
        return std::ranges::any_of(ported.vertices,
                                   [&ported](const DrawnVertex& vertex) {
                                       return !vertex.texture.empty() && std::bit_cast<float>(vertex.bits[1]) <
                                                                             static_cast<float>(ported.screen.height);
                                   });
    }

    void ExpectTheSameFrames(ParityTargets& targets, TooltipHost& host, const RecordedCase& ported)
    {
        const std::vector<GuiPiece>& pieces = host.pieces;
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        for (const GuiPiece& piece : pieces)
        {
            const Render::GuiDrawCommand& command = piece.command;
            if (!command.texture.has_value())
                continue;
            Data::Textures::LoadedTexture text = *host.documents.store.Find(*command.texture);
            const std::string name =
                std::format("text {:016x}", Fnv1a64(std::as_bytes(std::span(text.texture.pixels))));
            const Render::TextureSlot slot{
                static_cast<std::uint16_t>(Render::FirstTextTextureSlot.value + texts.size())};
            if (!texts.emplace(name, slot).second)
                continue;
            text.slot = slot.value;
            textures.push_back(std::move(text));
        }
        for (Data::Textures::LoadedTexture& texture : UploadedTo(host.documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());
        const Core::PixelSize screen = ported.screen;
        const ParityPictures ground =
            targets.Draw([screen](Render::Frame::SceneCanvas& canvas) { DrawTheGround(canvas.sprites, screen); });
        const ParityPictures drawnPorted = targets.Draw(
            [&](Render::Frame::SceneCanvas& canvas)
            {
                DrawTheGround(canvas.sprites, screen);
                const std::vector<DrawnVertex>& vertices = ported.vertices;
                for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
                {
                    const DrawnVertex& quad = vertices[first];
                    SetBlendOf(canvas.sprites, quad.blend);
                    const Render::Color color = ColorIn(quad.color);
                    std::optional<Render::TextureSlot> slot;
                    if (!quad.texture.empty())
                    {
                        const auto text = texts.find(quad.texture);
                        if (text == texts.end())
                            ADD_FAILURE() << "the documents drew no " << quad.texture;
                        else
                            slot = text->second;
                    }
                    canvas.sprites.Append({CornerIn(vertices[first]), CornerIn(vertices[first + 1]),
                                           CornerIn(vertices[first + 2]), CornerIn(vertices[first + 5])},
                                          {color, color, color, color}, slot);
                }
            });
        const ParityPictures drawn = targets.Draw(
            [&pieces, screen](Render::Frame::SceneCanvas& canvas)
            {
                DrawTheGround(canvas.sprites, screen);
                canvas.flushSprites();
                DrawAtTheGuisPoint(pieces, canvas);
            });
        if (ShowsLetters(ported))
        {
            // The letters are on both pictures: two of the ground alone would be "identical" too.
            EXPECT_NE(ComparePictures(drawnPorted.openGl, ground.openGl), PictureDifference{});
            EXPECT_NE(ComparePictures(drawnPorted.sdlGpu, ground.sdlGpu), PictureDifference{});
        }
        EXPECT_EQ(ComparePictures(drawn.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    TemporaryFolder m_folder{"tooltip-pixels"};
};
} // namespace Client::Tests
