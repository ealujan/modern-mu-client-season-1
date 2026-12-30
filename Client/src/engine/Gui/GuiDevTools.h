#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"
#include "EngineApi.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The skin tools of a development build (spec 2026-12-12, § 5): what the open windows read is looked at once a second
// and read again when it changes, every window is read again on demand (Ctrl+R), and RmlUi's debugger shows (F12). Only
// the app of a build with MU_SKIN_FOLDER makes them.
namespace Client::Gui
{
class ENGINE_API GuiDevTools
{
public:
    // The host, the skin files, the clock and the log outlive the tools.
    GuiDevTools(GuiHost& host, const ISkinFiles& skins, Core::IClock& clock, Core::Log& log);

    // Each frame; once a second of `clock`, the open windows' files against the last look. A changed style sheet is
    // read again and the window keeps its state (GuiHost::ReloadStyle); any other changed skin file reopens the window
    // with its model (GuiHost::Reopen); changed art is read again (GuiHost::ReloadArt), and reopens the window that had
    // failed to load it. A window on season1's document in place of its skin's reopens for any of its files or art, and
    // one whose style sheet RmlUi warns about reopens, so both show what Open would. The words' files (GuiHost::
    // WordFiles) are looked at too: a changed or a new one is read again, and every window reopens. The first look only
    // remembers.
    void Poll();
    // Every open window reopened, with the words and its art read again.
    void ReloadAll();
    // RmlUi's debugger on the last drawn window, or hidden (GuiHost::ToggleDebugger).
    void ToggleDebugger();

private:
    using Stamps = std::map<std::string, std::optional<std::int64_t>>;

    // The words read again if one of their files is among the changed ones, and every window with them: whether it was.
    [[nodiscard]] bool ReadChangedWords(const std::vector<GuiWindowFiles>& windows,
                                        const std::set<std::string>& changedFiles);
    // The files the tools look at: the windows' and the words'.
    [[nodiscard]] std::set<std::string> FilesOf(const std::vector<GuiWindowFiles>& windows) const;
    // The window reopened, and with it the rest of its set, unless this reload already did; if it does not load, it
    // stays as it was and the log says why.
    void Reopen(const GuiWindowFiles& window);
    // What to read again of `window`, of the skin files in `changedFiles` and the art in `changedArt`.
    void Follow(const GuiWindowFiles& window, const std::set<std::string>& changedFiles,
                const std::set<std::string>& changedArt);
    // Whether this reload already reopened the window's set, which read everything of it again.
    [[nodiscard]] bool SetWasReopened(const GuiWindowFiles& window) const;
    // The stamps of the files and art the windows list now and did not at this look: a reopen reads them for the first
    // time (a set stops at its first member that fails), and the next look must see them change.
    void RememberNew();
    // The window's style read again after `style` changed; reopened if RmlUi warns about it.
    void Restyle(const GuiWindowFiles& window, const std::string& style);

    GuiHost& m_host;
    const ISkinFiles& m_skins;
    Core::IClock& m_clock;
    Core::Log& m_log;
    std::optional<Core::Duration> m_lastLook;
    // The open windows' files, the words' and the art at the last look, with their stamps.
    Stamps m_files;
    Stamps m_art;
    // The sets the last reload opened again.
    std::set<std::uint32_t> m_reopened;
};
} // namespace Client::Gui
