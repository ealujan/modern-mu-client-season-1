#include "App/AuditFrameTarget.h"

#include "Assets/TextureSets.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <optional>

namespace Client::App
{
namespace
{
constexpr std::array<Render::TextureSlot, Assets::SandTextureSet.size()> Sands{
    Render::TextureSlot{Assets::SandTextureSet[0].slot}, Render::TextureSlot{Assets::SandTextureSet[1].slot}};
} // namespace

AuditFrameTarget::AuditFrameTarget(Render::Frame::IFrameTarget& target, Core::Log& log) : m_target(target), m_log(log)
{
}

void AuditFrameTarget::SetBackground(const glm::vec3& color)
{
    m_target.SetBackground(color);
}

Render::Frame::SceneCanvas& AuditFrameTarget::BeginFrame(Core::Duration frameClock)
{
    m_inner = &m_target.BeginFrame(frameClock);
    m_mark.reset();
    m_canvas.emplace(*m_inner);
    m_canvas->endScene = [this]
    {
        m_inner->endScene();
        if (!m_mark)
            m_mark = m_inner->sprites.Vertices().size();
    };
    m_canvas->flushSprites = [this]
    {
        Drop();
        m_inner->flushSprites();
        Follow();
    };
    m_canvas->flushGui = [this]
    {
        Drop();
        m_inner->flushGui();
        Follow();
    };
    return *m_canvas;
}

void AuditFrameTarget::Present()
{
    Drop();
    // The loading screens never end a scene: nothing of theirs is taken out.
    if (m_inner != nullptr && !m_mark && !m_saidNoSceneEnd)
    {
        m_saidNoSceneEnd = true;
        m_log.Warning("audit-gui: a frame without a scene end was not audited");
    }
    m_target.Present();
}

void AuditFrameTarget::Discard()
{
    m_target.Discard();
}

void AuditFrameTarget::Drop()
{
    if (!m_mark || m_inner == nullptr)
        return;
    for (const std::optional<Render::TextureSlot> texture : m_inner->sprites.DropFrom(*m_mark, Sands))
    {
        if (std::ranges::find(m_logged, texture) != m_logged.end())
            continue;
        m_logged.push_back(texture);
        if (texture)
            m_log.Warning("audit-gui: a quad of texture slot {:#x} was taken out", texture->value);
        else
            m_log.Warning("audit-gui: a quad without a texture was taken out");
    }
}

void AuditFrameTarget::Follow()
{
    if (m_mark)
        m_mark = std::min(*m_mark, m_inner->sprites.Vertices().size());
}
} // namespace Client::App
