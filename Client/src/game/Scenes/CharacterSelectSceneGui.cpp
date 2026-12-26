#include "Scenes/CharacterSelectScene.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CharacterBalloons.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/SelectionViews.h"
#include "Gui/CursorWindow.h"
#include "Gui/SelectionWindows.h"
#include "Input/InputState.h"
#include "Ui/CursorView.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameProjection.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "Gui/MessageWindows.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

// The selection's windows drawn by their season1 documents (front end Task 6). Each window keeps its steps, its buttons
// and its text field; its document draws what the ported drawing did, at the same turn of the frame, on a GUI draw list
// flushed around it, and gives back the zones the window reads its boxes from.
namespace Client::Scenes
{
namespace
{
// The document of one window, filled from its view and drawn on `canvas`, with the sprites flushed before it and the
// GUI after it, as the options panel's turn is.
template <typename View, typename Window>
void DrawDocument(Render::Frame::SceneCanvas& canvas, Window& window, const View& view,
                  const Render::CanvasTransform& on)
{
    window.Show(view, on);
    canvas.flushSprites();
    window.Draw(on, canvas.gui);
    canvas.flushGui();
}

// The base of 0x669c70(W, H, -1, 0).
constexpr float BaseAlpha = 128.0f / 255.0f;

// What the ported windows left in the batch for the next ported piece (handoff.txt): the blend with its alpha test and
// the white.
void LeaveTheBatchAs(Render::SpriteBatch& sprites, Render::BlendMode blend)
{
    sprites.SetBlend(blend);
    sprites.SetColor(Render::Color{});
}

// The base's: the normal blend and the black of alpha 0x80 with the texture off, as the ported base left them (Q-C75).
// The image goes into the batch and out again: the document drew it.
void LeaveTheBatchAsTheBaseDid(Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    Ui::DarkenTheWholeScreen(sprites, BaseAlpha);
    sprites.Restart();
}
} // namespace

// The cursor, the last thing drawn: 0x620a00(1), white and its document.
void CharacterSelectScene::DrawTheCursorOn(Render::Frame::SceneCanvas& canvas, const Input::InputState& input) const
{
    canvas.sprites.SetBlend(Render::BlendMode::Alpha);
    canvas.sprites.SetColor(Render::Color{});
    if (m_documents != nullptr)
        GameGui::DrawTheCursorWindow(*m_documents->cursor, Ui::FrontEndCursorOf(input, canvas.screen), canvas);
}

void CharacterSelectScene::OpenTheDocuments()
{
    CloseTheDocuments();
    if (m_context.gui == nullptr)
        return;
    auto opened = GameGui::SelectionWindows::Open(*m_context.gui);
    if (!opened.HasValue())
    {
        m_context.log.Warning("los documentos de la selección no abren: {}", opened.Error());
        CloseTheDocuments();
        return;
    }
    m_documents = std::move(opened).Value();
    auto messages = GameGui::MessageWindows::Open(*m_context.gui);
    if (messages.HasValue())
        m_messages = std::move(messages).Value();
    else
        m_context.log.Warning("los documentos de los mensajes no abren: {}", messages.Error());
    m_bar.SetZones(m_documents->bar->Zones());
    m_create.SetZones(m_documents->create->Zones());
    m_notice.SetZones(m_documents->notice->Zones());
    m_escape.SetZones(m_documents->menu->Zones());
}

void CharacterSelectScene::CloseTheDocuments()
{
    // The zones read the documents: the windows go back to the original's boxes before the documents are destroyed.
    m_bar.SetZones({});
    m_create.SetZones({});
    m_notice.SetZones({});
    m_escape.SetZones({});
    m_documents.reset();
    m_messages.reset();
}

void CharacterSelectScene::DrawTheBalloons(Render::Frame::SceneCanvas& canvas, const Render::Pass3D& pass,
                                           float fieldOfView)
{
    if (!m_balloons.IsBuilt())
    {
        return;
    }
    std::array<std::optional<FrontEnd::BalloonHead>, FrontEnd::BalloonCount> heads{};
    if (m_context.world != nullptr)
    {
        const auto projection = Kernel::MakeGameProjection(pass, fieldOfView);
        for (std::size_t slot = 0; slot < FrontEnd::BalloonCount; ++slot)
        {
            if (!m_balloons.IsShown(slot))
            {
                continue;
            }
            if (!projection.HasValue())
            {
                m_failure = "0x63ca76 → " + projection.Error();
                return;
            }
            // 0x63ca20: the record's x and y, and z plus 280 (0x6b8c78, a double) in a float's fstp.
            const Kernel::ActorState& actor = m_context.world->Actors()[slot];
            const glm::vec3 head{actor.position.x, actor.position.y,
                                 static_cast<float>(static_cast<double>(actor.position.z) +
                                                    static_cast<double>(FrontEnd::BalloonHeadHeight))};
            const auto point = Kernel::ProjectGamePoint(projection.Value(), head);
            if (!point.HasValue())
            {
                m_failure = "0x63ca76 → " + point.Error();
                return;
            }
            heads[slot] = FrontEnd::BalloonHead{.point = Ui::Point{point.Value().x, point.Value().y},
                                                .controlCode = actor.controlCode};
        }
    }
    // The balloons grow with the letters too: their boxes are the original's pixels.
    const Render::CanvasTransform projected = Render::ScreenLayout::For(canvas.screen).Grown(Render::Canvas::Projected);
    // The fill moves each balloon's image and finds the cut, with or without a document to draw it.
    const FrontEnd::BalloonsView view = m_balloons.ViewUpToTheCut(heads, projected.area);
    if (m_documents != nullptr)
    {
        DrawDocument(canvas, *m_documents->balloons, view, projected);
        // The last box and text drawn with the blend the frame reached them with (alpha, after the messages): the
        // white of the box's color.
        if (std::ranges::any_of(view.balloons, [](const FrontEnd::BalloonView& balloon) { return balloon.shown; }))
            LeaveTheBatchAs(canvas.sprites, Render::BlendMode::Alpha);
    }
    if (view.cut)
        m_failure = *view.cut;
}

void CharacterSelectScene::DrawTheBar(Render::Frame::SceneCanvas& canvas, std::string_view serverNotice)
{
    if (!m_bar.IsOpen() || m_documents == nullptr)
        return;
    const Render::CanvasTransform windows = WindowCanvas();
    DrawDocument(canvas, *m_documents->bar, m_bar.View(serverNotice, windows.area), windows);
    LeaveTheBatchAs(canvas.sprites, Render::BlendMode::Alpha);
}

void CharacterSelectScene::DrawTheNotice(Render::Frame::SceneCanvas& canvas)
{
    if (!m_notice.IsOpen() || m_documents == nullptr)
        return;
    const Render::CanvasTransform windows = WindowCanvas();
    DrawDocument(canvas, *m_documents->notice, m_notice.View(windows.area), windows);
    LeaveTheBatchAs(canvas.sprites, Render::BlendMode::Alpha);
}

void CharacterSelectScene::DrawTheEscapeWindow(Render::Frame::SceneCanvas& canvas)
{
    if (!m_escape.IsOpen() || m_documents == nullptr)
        return;
    const Render::CanvasTransform windows = WindowCanvas();
    DrawDocument(canvas, *m_documents->menu, m_escape.View(windows.area), windows);
    LeaveTheBatchAs(canvas.sprites, Render::BlendMode::Alpha);
}

// 0x66a050: the window's base; 0x63e460: the preview in its own pass, without clearing the depth (it is tested
// against the selection pass's, as in the original); and 0x63e0a0: the rest, on top.
void CharacterSelectScene::DrawTheCreateWindow(Render::Frame::SceneCanvas& canvas)
{
    if (!m_create.IsOpen())
        return;
    const Render::CanvasTransform windows = WindowCanvas();
    if (m_documents == nullptr)
    {
        DrawThePreview(canvas, windows);
        return;
    }
    DrawDocument(canvas, *m_documents->createBase, FrontEnd::CreateBaseView{}, windows);
    LeaveTheBatchAsTheBaseDid(canvas.sprites);
    // The window is filled and shown before the preview, which reads this frame's `vista`; it is drawn after it, so
    // that the order stays base, 3D, window. The name is measured on the windows' canvas, as the ported window did.
    FrontEnd::CreateView view;
    {
        const Render::CanvasScope center(canvas.sprites, windows);
        view = m_create.View(canvas.text, windows.area);
    }
    m_documents->create->Show(view, windows);
    DrawThePreview(canvas, windows);
    if (m_failure)
        return;
    canvas.flushSprites();
    m_documents->create->Draw(windows, canvas.gui);
    canvas.flushGui();
    LeaveTheBatchAs(canvas.sprites, Render::BlendMode::Alpha);
}
} // namespace Client::Scenes
