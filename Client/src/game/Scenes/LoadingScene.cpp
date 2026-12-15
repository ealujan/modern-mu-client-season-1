#include "Scenes/LoadingScene.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoadingViews.h"
#include "Crt/CrtRandom.h"
#include "Gui/LoadingWindows.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/ScreenLayout.h"
#include "Render/UiImage.h"
#include "Assets/FaunaModels.h"
#include "Assets/GameModels.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Assets/SceneTextures.h"
#include "Assets/TextureSets.h"
#include "Kernel/WorldState.h"
#include "Session/ModuleStates.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// The size the loading UI is designed in: the inverses of 0x6ba884 and 0x6ba880.
constexpr int DesignWidth = 800;
constexpr int DesignHeight = 600;
// The bar's width (0x6404b0), the one 0x640580 scales.
constexpr std::uint32_t BarWidth = 656;
} // namespace

LoadingScene::LoadingScene(const SceneContext& context, Assets::GameModels* models)
    : m_context(context), m_models(models), m_textures(context.textures, Assets::LoadingTextureSet)
{
}

Core::Expected<void, std::string> LoadingScene::Enter()
{
    // The set stays loaded for the original's texture slots and the characterization `state` column; the document
    // draws from the GUI's own copy of the art.
    auto loaded = m_textures.Load(m_context.dataRoot);
    if (!loaded.HasValue())
        return loaded;
    if (m_context.gui != nullptr)
    {
        auto opened = GameGui::LoadingWindows::OpenLoading(*m_context.gui);
        if (opened.HasValue())
            m_window = std::move(opened).Value();
        else
            m_context.log.Warning("el documento de la carga no abre: {}", opened.Error());
    }
    return loaded;
}

void LoadingScene::Step(const Input::InputState& /*input*/)
{
    if (m_failed)
    {
        return;
    }
    if (m_progress < LoadingAdvances)
    {
        ++m_progress;
        // 0x61ccb0's advance 1 reads the models (0x60dbe0 and 0x60ff50) and their textures.
        if (m_progress == 1 && m_models != nullptr)
        {
            if (auto loaded = LoadModels(); !loaded.HasValue())
            {
                m_context.log.Error("la carga no puede seguir: {}", loaded.Error());
                m_failed = true;
            }
        }
        return;
    }
    m_done = true;
}

Core::Expected<void, std::string> LoadingScene::LoadModels()
{
    // 0x60dc4c picks the global table's base before opening the first BMD; the owner keeps that choice even if a file
    // fails or the loading is entered again.
    if (m_context.states != nullptr && m_context.cloth != nullptr)
    {
        auto& fauna = m_context.states->assets.fauna;
        if (!fauna.PrefixOffset())
        {
            constexpr int NativePrefixMask = 1023;
            const auto offset = static_cast<std::uint16_t>(m_context.cloth->random.Next() & NativePrefixMask);
            if (auto initialized = fauna.InitializePrefix(offset); !initialized.HasValue())
                return initialized;
        }
    }
    return m_models->Load(m_context.dataRoot, m_context.textures, m_context.log);
}

FrontEnd::LoadingView LoadingScene::View(Core::PixelSize screen) const
{
    // 0x640580(actual, 10): 656 · actual / 10, in unsigned integers (with actual from 0 to 10, the same as signed).
    return FrontEnd::LoadingView{
        .scaleX = Render::DesignScale(screen.width, DesignWidth),
        .scaleY = Render::DesignScale(screen.height, DesignHeight),
        .barWidth = static_cast<std::int32_t>(BarWidth * static_cast<std::uint32_t>(m_progress) / LoadingAdvances)};
}

// The 800 × 600 design on the center canvas, with black beside it (ADR 0031): the document draws it between two
// flushes.
void LoadingScene::Render(Render::Frame::SceneCanvas& canvas)
{
    if (m_window == nullptr)
        return;
    const Render::CanvasTransform center = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Center);
    m_window->Show(View(center.area), center);
    canvas.flushSprites();
    m_window->Draw(center, canvas.gui);
    canvas.flushGui();
    // What the ported drawing left for the next piece: the normal blend (0x620a00(1)).
    canvas.sprites.SetBlend(Render::BlendMode::Alpha);
}

void LoadingScene::Leave()
{
    m_window.reset();
    m_textures.Release();
}

std::optional<Kernel::SceneId> LoadingScene::Next() const
{
    if (m_done)
    {
        return Kernel::SceneId::Login;
    }
    return std::nullopt;
}

bool LoadingScene::WantsToQuit() const
{
    return m_failed;
}

bool LoadingScene::WantsTextInput() const
{
    return false;
}

bool LoadingScene::HoldsTheLastFrame() const
{
    return false;
}

int LoadingScene::Progress() const
{
    return m_progress;
}
} // namespace Client::Scenes
