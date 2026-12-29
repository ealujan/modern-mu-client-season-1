#pragma once

#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Render/Frame/SceneWorld.h"
#include "Render/GuiDrawList.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/Skin/SkinnedDraws.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/IWorldView.h"
#include "Render/Frame/SceneCanvas.h"
#include "support/RecordingTextDrawer.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

// The scene tests' IFrameTarget, in place of main.cpp's Gl::GlFrameTarget: it gives a canvas with a real SpriteBatch,
// the RecordingTextDrawer and a recording world, and stores each frame as a list of what was drawn, in the order GL
// would draw it: each batch quad (with its texture, blending, alpha test and vertices), each text (the marker quad,
// with what the scene asked for), each 2D end (flushSprites), each world 3D pass, with its pass, and each end of the
// models pass (flushModels), with its runs and vertices. The batch is recorded when a run ends: at a 2D end, at a 3D
// pass or at Present. A BeginFrame with the previous frame open, or a Present without a frame or with models without
// their end, fail the test.
namespace Client::Tests
{
// One command of the GUI's draw list with the mesh it draws, copied before the list is cleared: the vertices keep their
// float bits.
struct RecordedGuiCommand
{
    Render::GuiDrawCommand command;
    std::vector<Render::GuiVertex> vertices;
    std::vector<std::uint32_t> indices;
};

struct FrameEvent
{
    enum class Kind : std::uint8_t
    {
        Quad,
        Text,
        Flush,
        World,
        Models,
        GuiFlush,
    };
    Kind kind = Kind::Quad;
    // Quad and Text: the run's state and the quad's six vertices.
    std::optional<Render::TextureSlot> texture;
    Render::BlendMode blend = Render::BlendMode::Alpha;
    bool alphaTest = true;
    std::array<Render::SpriteVertex, 6> vertices{};
    // Text: what the scene asked for.
    RecordedText text;
    // World.
    Render::Frame::SceneWorld world{};
    // World and Models: the pass.
    std::optional<Render::Pass3D> pass;
    // Models: the batch's runs and vertices.
    std::vector<Render::ModelDrawCommand> modelCommands;
    std::vector<Render::ModelVertex> modelVertices;
    // GuiFlush: the draw list's commands, in order.
    std::vector<RecordedGuiCommand> guiCommands;
};

// The GuiFlush event of `list`'s commands, with the meshes they draw. The mesh ids are left out: they only count up.
inline FrameEvent RecordedGuiFlush(const Render::GuiDrawList& list)
{
    FrameEvent event;
    event.kind = FrameEvent::Kind::GuiFlush;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        const auto indices = list.Indices(command.mesh);
        event.guiCommands.push_back(RecordedGuiCommand{.command = command,
                                                       .vertices = {vertices.begin(), vertices.end()},
                                                       .indices = {indices.begin(), indices.end()}});
    }
    return event;
}

struct RecordedFrame
{
    Core::Duration clock{};
    // What SetBackground left when the frame began.
    glm::vec3 background{0.0f, 0.0f, 0.0f};
    bool presented = false;
    bool discarded = false;
    std::vector<FrameEvent> events;
    // The events before the render scale's mark (SceneCanvas::endScene); empty without one. FrameDigest leaves it out.
    std::optional<std::size_t> sceneEnd;
};

class RecordingFrameTarget final : public Render::Frame::IFrameTarget
{
public:
    explicit RecordingFrameTarget(Core::PixelSize screen = {.width = 640, .height = 480})
        : m_screen(screen), m_text(m_sprites),
          m_world([this](Render::Frame::SceneWorld world, const Render::Pass3D& pass) { RecordWorld(world, pass); })
    {
    }

    RecordingFrameTarget(const RecordingFrameTarget&) = delete;
    RecordingFrameTarget& operator=(const RecordingFrameTarget&) = delete;

    void SetBackground(const glm::vec3& color) override
    {
        m_background = color;
    }

    Render::Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override
    {
        if (FrameOpen())
        {
            ADD_FAILURE() << "BeginFrame con el frame anterior sin Present";
        }
        RecordedFrame frame;
        frame.clock = frameClock;
        frame.background = m_background;
        frames.push_back(std::move(frame));
        m_sprites.Begin(m_screen);
        m_models.Begin(Render::Pass3D{}, false);
        m_synced = 0;
        m_canvas.emplace(Render::Frame::SceneCanvas{.sprites = m_sprites,
                                                    .text = m_text,
                                                    .measure = m_text,
                                                    .world = m_world,
                                                    .models = m_models,
                                                    .gui = m_gui,
                                                    .flushSprites = [this] { Flush(); },
                                                    .flushModels = [this] { FlushModels(); },
                                                    .flushGui = [this] { FlushGui(); },
                                                    .endScene = [this] { MarkTheSceneEnd(); },
                                                    .screen = m_screen,
                                                    .frameClock = frameClock});
        return *m_canvas;
    }

    void Present() override
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "Present sin BeginFrame";
            return;
        }
        Sync();
        if (!m_models.Vertices().empty() || m_models.SkinnedDrawCount() > 0)
        {
            ADD_FAILURE() << "Present con modelos sin flushModels";
        }
        frames.back().presented = true;
    }

    void Discard() override
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "Discard sin BeginFrame";
            return;
        }
        frames.back().discarded = true;
    }

    // Whether a frame is between its BeginFrame and its Present or Discard.
    [[nodiscard]] bool FrameOpen() const
    {
        return !frames.empty() && !frames.back().presented && !frames.back().discarded;
    }

    // The frame's batch, as the scene left it now (for a test that reads what a piece hands to the next).
    [[nodiscard]] const Render::SpriteBatch& Sprites() const
    {
        return m_sprites;
    }

    // The drawing area of the following frames, as when the window changes.
    void SetScreen(Core::PixelSize screen)
    {
        m_screen = screen;
    }
    [[nodiscard]] Core::PixelSize Screen() const
    {
        return m_screen;
    }

    // The texts the scenes asked for, in order, from all frames.
    [[nodiscard]] const std::vector<RecordedText>& Texts() const
    {
        return m_text.texts;
    }

    std::vector<RecordedFrame> frames;
    // Shown the GUI's commands at each of its points of the frame (flushGui), before they are cleared.
    std::function<void(const Render::GuiDrawList&)> onGui;
    // Shown the batch at each end of the 2D (flushSprites), with its state, before it is emptied.
    std::function<void(const Render::SpriteBatch&)> onFlush;
    // The same at each end of the models' pass (flushModels): the batch there is the 2D's, untouched by the pass.
    std::function<void(const Render::SpriteBatch&)> onFlushModels;

    // Off, a models pass is recorded without its commands and vertices: for a replay that reads none of them, where the
    // world's triangles are a good part of the time.
    bool keepModels = true;

    // The text drawer the scenes draw through.
    [[nodiscard]] RecordingTextDrawer& TextDrawer()
    {
        return m_text;
    }

private:
    // A world that calls `draw`.
    class WorldRecorder final : public Render::Frame::IWorldView
    {
    public:
        template <typename Draw> explicit WorldRecorder(Draw draw) : m_draw(std::move(draw)) {}

        void Draw(Render::Frame::SceneWorld world, const Render::Pass3D& pass) override
        {
            m_draw(world, pass);
        }

    private:
        std::function<void(Render::Frame::SceneWorld, const Render::Pass3D&)> m_draw;
    };

    // Records the batch quads not recorded yet, in order.
    void Sync()
    {
        const auto vertices = m_sprites.Vertices();
        for (const Render::DrawCommand& command : m_sprites.Commands())
        {
            for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
            {
                if (first < m_synced)
                {
                    continue;
                }
                FrameEvent event;
                event.texture = command.texture;
                event.blend = command.blend;
                event.alphaTest = command.alphaTest;
                for (std::size_t i = 0; i < event.vertices.size(); ++i)
                {
                    event.vertices[i] = vertices[first + i];
                }
                if (command.texture == TextMarkerSlot)
                {
                    event.kind = FrameEvent::Kind::Text;
                    if (m_textsSynced < m_text.texts.size())
                    {
                        event.text = m_text.texts[m_textsSynced];
                    }
                    ++m_textsSynced;
                }
                frames.back().events.push_back(event);
            }
        }
        m_synced = vertices.size();
    }

    // The end of the 2D: the batch is drawn and left empty, with its state.
    void Flush()
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "flushSprites sin frame";
            return;
        }
        if (onFlush)
            onFlush(m_sprites);
        Sync();
        FrameEvent flush;
        flush.kind = FrameEvent::Kind::Flush;
        frames.back().events.push_back(flush);
        m_sprites.Restart();
        m_synced = 0;
    }

    // The GUI's point: its commands are recorded (after the batch quads before them), drawn and cleared; the meshes
    // stay.
    void FlushGui()
    {
        if (onGui)
        {
            onGui(m_gui);
        }
        if (!m_gui.Commands().empty())
        {
            if (!FrameOpen())
            {
                ADD_FAILURE() << "flushGui sin frame";
                return;
            }
            Sync();
            frames.back().events.push_back(RecordedGuiFlush(m_gui));
        }
        m_gui.ClearCommands();
    }

    // The render scale's mark: where it came, once per frame, after the batch quads before it.
    void MarkTheSceneEnd()
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "endScene sin frame";
            return;
        }
        Sync();
        RecordedFrame& frame = frames.back();
        if (!frame.sceneEnd)
        {
            frame.sceneEnd = frame.events.size();
        }
    }

    // The end of the models pass: the batch is recorded and left empty, with the same pass.
    void FlushModels()
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "flushModels sin frame";
            return;
        }
        if (onFlushModels)
            onFlushModels(m_sprites);
        Sync();
        FrameEvent event;
        event.kind = FrameEvent::Kind::Models;
        event.pass = m_models.Pass();
        if (keepModels)
            CopyTheModels(event);
        frames.back().events.push_back(std::move(event));
        const auto state = m_models.State();
        m_models.Begin(m_models.Pass(), false);
        m_models.SetState(state);
    }

    // The skinned draws as the triangles they stand for, as a backend without skinning draws them.
    void CopyTheModels(FrameEvent& event)
    {
        const Render::ModelBatch* recorded = &m_models;
        if (m_models.SkinnedDrawCount() > 0)
        {
            Render::ExpandSkinnedDraws(m_models, m_expandedModels);
            recorded = &m_expandedModels;
        }
        event.modelCommands.assign(recorded->Commands().begin(), recorded->Commands().end());
        event.modelVertices.assign(recorded->Vertices().begin(), recorded->Vertices().end());
    }

    void RecordWorld(Render::Frame::SceneWorld world, const Render::Pass3D& pass)
    {
        if (!FrameOpen())
        {
            ADD_FAILURE() << "el pase 3D sin frame";
            return;
        }
        Sync();
        FrameEvent event;
        event.kind = FrameEvent::Kind::World;
        event.world = world;
        event.pass = pass;
        frames.back().events.push_back(event);
    }

    Core::PixelSize m_screen;
    glm::vec3 m_background{0.0f, 0.0f, 0.0f};
    Render::SpriteBatch m_sprites;
    Render::ModelBatch m_models;
    Render::GuiDrawList m_gui;
    Render::ModelBatch m_expandedModels;
    RecordingTextDrawer m_text;
    WorldRecorder m_world;
    std::optional<Render::Frame::SceneCanvas> m_canvas;
    // How many batch vertices were already recorded, and how many texts.
    std::size_t m_synced = 0;
    std::size_t m_textsSynced = 0;
};
} // namespace Client::Tests
