#include "Scenes/LoginScene.h"

#include "Core/PixelSize.h"
#include "Gui/LoginWindows.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteVertex.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Gui/CursorWindow.h"
#include "Ui/CursorView.h"
#include "Ui/NewUi.h"
#include "Ui/OldEditInput.h"
#include "Ui/OldWindowDraw.h"
#include "Kernel/HudState.h"
#include "Gui/MessageWindows.h"

#include <memory>
#include <utility>

// The login's windows drawn by their season1 documents (front end Task 4). Each window keeps its steps, its buttons and
// its text fields; its document draws what the ported drawing did, at the same turn of the frame, on a GUI draw list
// flushed around it, and gives back the zones the window reads its boxes from.
namespace Client::Scenes
{
namespace
{
// glColor3f(0.8, 0.7, 0.6), the texts' (0x6353d0).
constexpr Render::Color TextColor{0.8f, 0.7f, 0.6f, 1.0f};

// What the ported windows left in the batch for the next ported piece: the blend with its alpha test and the white
// (handoff.txt). The account window's EDITs leave the test off.
void LeaveTheBatchAsThePortedWindowDid(Render::SpriteBatch& sprites, bool testOff)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (testOff)
        sprites.SetBlendWithoutAlphaTest();
    sprites.SetColor(Render::Color{});
}
} // namespace

void LoginScene::OpenTheDocuments()
{
    CloseTheDocuments();
    if (m_context.gui == nullptr)
        return;
    auto opened = GameGui::LoginWindows::Open(*m_context.gui);
    if (!opened.HasValue())
    {
        m_context.log.Warning("los documentos de la entrada no abren: {}", opened.Error());
        CloseTheDocuments();
        return;
    }
    m_documents = std::move(opened).Value();
    auto messages = GameGui::MessageWindows::Open(*m_context.gui);
    if (messages.HasValue())
        m_messages = std::move(messages).Value();
    else
        m_context.log.Warning("los documentos de los mensajes no abren: {}", messages.Error());
    m_login.SetZones(m_documents->login->Zones());
    m_serverList.SetZones(m_documents->servers->Zones());
    m_menuBar.SetZones(m_documents->bar->Zones());
    m_credits.SetZones(m_documents->credits->Zones());
    m_escape.SetZones(m_documents->menu->Zones());
    m_notice.SetZones(m_documents->notice->Zones());
}

void LoginScene::CloseTheDocuments()
{
    // The zones read the documents: the windows go back to the original's boxes before the documents are destroyed.
    m_login.SetZones({});
    m_serverList.SetZones({});
    m_menuBar.SetZones({});
    m_credits.SetZones({});
    m_escape.SetZones({});
    m_notice.SetZones({});
    m_documents.reset();
    m_messages.reset();
}

// 9: the cursor, the last thing drawn: 0x620a00(1), white and its document.
void LoginScene::DrawTheCursorOn(Render::Frame::SceneCanvas& canvas, const Input::InputState& input)
{
    canvas.sprites.SetBlend(Render::BlendMode::Alpha);
    canvas.sprites.SetColor(Render::Color{});
    if (m_documents != nullptr)
        GameGui::DrawTheCursorWindow(*m_documents->cursor, Ui::FrontEndCursorOf(input, canvas.screen), canvas);
}

// 6: the texts, with the additive blend that remained (0x554000 does not change it).
void LoginScene::DrawTheTextsOn(Render::Frame::SceneCanvas& canvas)
{
    canvas.sprites.SetColor(TextColor);
    if (m_documents == nullptr)
        return;
    const Render::CanvasTransform center = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Center);
    m_documents->texts->Show(TextsView(canvas.text, canvas.screen), center);
    canvas.flushSprites();
    m_documents->texts->Draw(center, canvas.gui);
    canvas.flushGui();
}

namespace
{
// What the login window's view reads of the DC and the arrow keys.
Ui::OldWindowDrawContext LoginContext(Render::Frame::SceneCanvas& canvas, Kernel::HudState& hud,
                                      const Input::InputState* input)
{
    return Ui::OldWindowDrawContext{.sprites = canvas.sprites,
                                    .measure = canvas.text,
                                    .dcFont = hud.dcFont,
                                    .textColors = hud.textColors,
                                    .arrowHeld = input != nullptr && Ui::AnArrowIsDown(*input)};
}
} // namespace

// 8: the UI (0x65fe00), each window with its image and its color, from the tail to the head: the last one opened or
// pressed on top (Q-C84).
void LoginScene::DrawTheWindowsOn(Render::Frame::SceneCanvas& canvas, Kernel::HudState& hud)
{
    Render::SpriteBatch& sprites = canvas.sprites;
    if (m_documents != nullptr)
    {
        const Render::CanvasTransform windowCanvas = WindowCanvas();
        const Core::PixelSize screen = windowCanvas.area;
        const auto drawn = [&canvas](auto& window, const auto& view, const Render::CanvasTransform& on)
        {
            window.Show(view, on);
            canvas.flushSprites();
            window.Draw(on, canvas.gui);
            canvas.flushGui();
        };
        for (Ui::NewUiWindow* window : m_ui.DrawOrder())
        {
            if (!window->IsOpen())
                continue;
            bool testOff = false;
            if (window == &m_serverList)
            {
                drawn(*m_documents->servers, m_serverList.View(screen), windowCanvas);
            }
            else if (window == &m_menuBar)
            {
                drawn(*m_documents->bar, m_menuBar.View(screen), windowCanvas);
            }
            else if (window == &m_login)
            {
                const Ui::OldWindowDrawContext context = LoginContext(canvas, hud, m_context.input);
                drawn(*m_documents->login, m_login.View(context, screen), windowCanvas);
                testOff = true;
            }
            else if (window == &m_notice)
            {
                drawn(*m_documents->notice, m_notice.View(screen), windowCanvas);
            }
            else if (window == &m_escape)
            {
                drawn(*m_documents->menu, m_escape.View(screen), windowCanvas);
            }
            else if (window == &m_credits)
            {
                const Render::CanvasTransform creditsCanvas = CreditsCanvas();
                drawn(*m_documents->credits, m_credits.View(creditsCanvas.area), creditsCanvas);
            }
            LeaveTheBatchAsThePortedWindowDid(sprites, testOff);
        }
    }
    // The options panel over them, under the cursor.
    if (m_options.IsOpen())
    {
        canvas.flushSprites();
        m_options.Render(canvas.gui, canvas.screen);
        canvas.flushGui();
    }
}
} // namespace Client::Scenes
