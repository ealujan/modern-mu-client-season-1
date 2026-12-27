#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"
#include "Render/Frame/IFrameTarget.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <optional>
#include <vector>

namespace Client::App
{
// --audit-gui: the frame target that shows that the interface is only documents. It hands the frames on to the real
// one and, of the batch's 2D after the scene's end (SceneCanvas::endScene), takes out all but the sands before it is
// drawn. A window that goes missing with it is drawn outside the documents. Each texture it takes out is logged once.
class AuditFrameTarget final : public Render::Frame::IFrameTarget
{
public:
    AuditFrameTarget(Render::Frame::IFrameTarget& target, Core::Log& log);

    void SetBackground(const glm::vec3& color) override;
    Render::Frame::SceneCanvas& BeginFrame(Core::Duration frameClock) override;
    void Present() override;
    void Discard() override;

private:
    void Drop();
    // After the real target drew, which may leave the batch empty: the mark cannot pass its end.
    void Follow();

    Render::Frame::IFrameTarget& m_target;
    Core::Log& m_log;
    Render::Frame::SceneCanvas* m_inner = nullptr;
    std::optional<Render::Frame::SceneCanvas> m_canvas;
    // The batch's first vertex of the interface; none before the scene's end.
    std::optional<std::size_t> m_mark;
    std::vector<std::optional<Render::TextureSlot>> m_logged;
    bool m_saidNoSceneEnd = false;
};
} // namespace Client::App
