#pragma once

#include "Render/Frame/SceneText.h"

#include <filesystem>
#include <memory>

namespace Client::Core
{
class Log;
}

namespace Client::Platform::Sdl
{
class Window;
}

namespace Client::Render::Gl
{
class TextureTable;
}

// Spike (never merged): the interface on RmlUi, identical to the ported one. Off unless the environment variable
// MURET_SPIKE_RMLUI is set; its value is a comma list of the pieces RmlUi draws instead of the ported code (today:
// bar). Each piece's documents draw with the game's own textures at the points of the 2D where the ported code would
// have drawn them (SpriteBatch::Mark), so what is drawn before and after them stays as it was.
namespace Client::App::Spike
{
class RmlSpike
{
public:
    // nullptr if the variable is not set (or nothing could start: the reason goes to the log). `assets` is the folder
    // with identical/ (MURET_SPIKE_DIR, or Spike/ beside the data folder). `textures` is the scenes' table, whose
    // slots the documents name.
    // `fonts` opens the client's own fonts for a layout: the documents' texts are rasterized with them, into the
    // spike's own text slots of `textures`.
    [[nodiscard]] static std::unique_ptr<RmlSpike> FromEnvironment(Platform::Sdl::Window& window,
                                                                   Render::Gl::TextureTable& textures,
                                                                   Render::Frame::RasterizerFactory fonts,
                                                                   const std::filesystem::path& assets, Core::Log& log);
    ~RmlSpike();
    RmlSpike(const RmlSpike&) = delete;
    RmlSpike& operator=(const RmlSpike&) = delete;

    // Once a frame, before the swap: the per-frame statistics.
    void EndFrame();

private:
    struct Impl;
    explicit RmlSpike(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};
} // namespace Client::App::Spike
