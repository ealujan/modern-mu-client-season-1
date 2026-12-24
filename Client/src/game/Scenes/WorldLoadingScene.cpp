#include "Scenes/WorldLoadingScene.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoadingViews.h"
#include "Gui/LoadingWindows.h"
#include "Input/InputState.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Movement/GameMovementState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/ScreenLayout.h"
#include "Render/UiImage.h"
#include "Assets/SceneTextures.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Assets/TextureSets.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"

#include <optional>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
constexpr int MosaicWidth = 800;
constexpr int MosaicHeight = 600;
} // namespace

WorldLoadingScene::WorldLoadingScene(const SceneContext& context)
    : m_context(context), m_textures(context.textures, Assets::WorldLoadingTextureSet)
{
}

Core::Expected<void, std::string> WorldLoadingScene::Enter()
{
    if (m_context.world == nullptr || m_context.cloth == nullptr)
    {
        return Core::Unexpected(
            std::string("la carga del mundo no entra sin el WorldState y el rand() de la CRT: el contador de la "
                        "espera vive ahí y su cierre gasta rand()"));
    }
    Session::RuntimeStates& runtime = m_context.world->States();
    // 0x63571d: with the flag up it skips the counter, the flag and the textures, and draws with the UI's mosaic
    // object, which outside this call is null (0x65ed2e, 0x635a87): 0x647650 would read it at [8 + 0xa0]. The selection
    // always lowers it before going to scene 3 and nobody else writes it, so the original does not get here; MuRet
    // should not either.
    if (m_context.world->LoadingOnceFlag() != 0)
    {
        return Core::Unexpected(
            std::string("la carga del mundo encontró levantada la bandera 0x7d3a13e: el original no llega a esa "
                        "rama, que dibuja con el mosaico nulo (0x635a52)"));
    }
    {
        // 0x635723..0x635963: opens the counter, writes 0x98967f and closes it (0x412890).
        const Models::LogicalAccess access(runtime.movement.warpDepth, m_context.cloth->random,
                                           Models::SmallLogicalCloseRandoms);
        runtime.movement.warpCounter = Movement::WorldLoadingWait;
    }
    // 0x635980, before the textures.
    m_context.world->LoadingOnceFlag() = 1;
    // The set stays loaded for the original's texture slots and the characterization `state` column; the document
    // draws from the GUI's own copy of the art.
    auto loaded = m_textures.Load(m_context.dataRoot);
    if (!loaded.HasValue())
        return loaded;
    if (m_context.gui != nullptr)
    {
        auto opened = GameGui::LoadingWindows::OpenWorldLoading(*m_context.gui);
        if (opened.HasValue())
            m_window = std::move(opened).Value();
        else
            m_context.log.Warning("el documento de la carga del mundo no abre: {}", opened.Error());
    }
    return loaded;
}

void WorldLoadingScene::Step(const Input::InputState& /*input*/)
{
    m_done = m_drawn;
}

FrontEnd::WorldLoadingView WorldLoadingScene::View(Core::PixelSize screen) const
{
    return FrontEnd::WorldLoadingView{.scaleX = Render::DesignScale(screen.width, MosaicWidth),
                                      .scaleY = Render::DesignScale(screen.height, MosaicHeight)};
}

// The 800 × 600 design on the center canvas, with black beside it (ADR 0031): the document draws it between two
// flushes.
void WorldLoadingScene::Render(Render::Frame::SceneCanvas& canvas)
{
    if (m_window != nullptr)
    {
        const Render::CanvasTransform center =
            Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Center);
        m_window->Show(View(center.area), center);
        canvas.flushSprites();
        m_window->Draw(center, canvas.gui);
        canvas.flushGui();
        // What the ported drawing left for the next piece: the normal blend (0x620a00(1)).
        canvas.sprites.SetBlend(Render::BlendMode::Alpha);
    }
    m_drawn = true;
}

void WorldLoadingScene::Leave()
{
    m_window.reset();
    m_textures.Release();
}

std::optional<Kernel::SceneId> WorldLoadingScene::Next() const
{
    return m_done ? std::optional<Kernel::SceneId>{Kernel::SceneId::Game} : std::nullopt;
}

bool WorldLoadingScene::WantsToQuit() const
{
    return false;
}

bool WorldLoadingScene::WantsTextInput() const
{
    return false;
}

bool WorldLoadingScene::HoldsTheLastFrame() const
{
    return false;
}
} // namespace Client::Scenes
