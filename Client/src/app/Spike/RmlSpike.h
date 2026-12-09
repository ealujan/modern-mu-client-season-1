#pragma once

#include <cstdint>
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

// Spike (never merged): RmlUi documents in MU's look, drawn over the live game just before the swap. Off unless the
// environment variable MURET_SPIKE_RMLUI is set; its value is a comma list of the documents to show (bar, inventory,
// chat, tooltip, login, selection). docs/superpowers/plans/2026-12-07-hd-interface.md, Task 1.
namespace Client::App::Spike
{
// What the client shows now, which decides the documents: the game's (bar, inventory, chat, tooltip), the login's
// account window (login), the server list (servers), the selection (selection). None: no spike document.
enum class Screen : std::uint8_t
{
    None,
    Account,
    ServerList,
    Selection,
    Game,
};

class RmlSpike
{
public:
    // nullptr if the variable is not set (or nothing could start: the reason goes to the log). `assets` is the folder
    // with fonts/, art/ and rml/ (MURET_SPIKE_DIR, or Spike/ beside the data folder).
    [[nodiscard]] static std::unique_ptr<RmlSpike> FromEnvironment(Platform::Sdl::Window& window,
                                                                   const std::filesystem::path& assets, Core::Log& log);
    ~RmlSpike();
    RmlSpike(const RmlSpike&) = delete;
    RmlSpike& operator=(const RmlSpike&) = delete;

    // Update and Render, in the framebuffer the game just finished and with its GL state put back after.
    void Draw(Screen screen);

private:
    struct Impl;
    explicit RmlSpike(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};
} // namespace Client::App::Spike
