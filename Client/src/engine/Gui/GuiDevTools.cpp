#include "Gui/GuiDevTools.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr Core::Duration LookInterval = std::chrono::seconds{1};
constexpr std::string_view StyleSheetExtension = ".rcss";

std::set<std::string> SkinFilesOf(const std::vector<GuiWindowFiles>& windows)
{
    std::set<std::string> files;
    for (const GuiWindowFiles& window : windows)
    {
        files.insert(window.skinFiles.begin(), window.skinFiles.end());
    }
    return files;
}

std::set<std::string> ArtOf(const std::vector<GuiWindowFiles>& windows)
{
    std::set<std::string> art;
    for (const GuiWindowFiles& window : windows)
    {
        art.insert(window.art.begin(), window.art.end());
    }
    return art;
}

// The files whose stamp is not the one `stamps` had for them; `stamps` keeps the new ones, of these files only. A file
// it did not have is not a change.
template <class StampOf>
std::set<std::string> Look(std::map<std::string, std::optional<std::int64_t>>& stamps,
                           const std::set<std::string>& files, const StampOf& stampOf)
{
    std::set<std::string> changed;
    std::map<std::string, std::optional<std::int64_t>> now;
    for (const std::string& file : files)
    {
        const std::optional<std::int64_t> stamp = stampOf(file);
        const auto before = stamps.find(file);
        if (before != stamps.end() && before->second != stamp)
        {
            changed.insert(file);
        }
        now.emplace(file, stamp);
    }
    stamps = std::move(now);
    return changed;
}
} // namespace

GuiDevTools::GuiDevTools(GuiHost& host, const ISkinFiles& skins, Core::IClock& clock, Core::Log& log)
    : m_host(host), m_skins(skins), m_clock(clock), m_log(log)
{
}

void GuiDevTools::Poll()
{
    const Core::Duration now = m_clock.Now();
    if (m_lastLook.has_value() && now - *m_lastLook < LookInterval)
    {
        return;
    }
    m_lastLook = now;
    const std::vector<GuiWindowFiles> windows = m_host.OpenFiles();
    const std::set<std::string> changedFiles =
        Look(m_files, SkinFilesOf(windows), [this](const std::string& file) { return m_skins.Stamp(file); });
    const std::set<std::string> changedArt =
        Look(m_art, ArtOf(windows), [this](const std::string& source) { return m_host.ArtStamp(source); });
    // The art first: a window that reopens reads it anew.
    for (const std::string& source : changedArt)
    {
        m_log.Info("{} changed: it is read again", source);
        m_host.ReloadArt(source);
    }
    for (const GuiWindowFiles& window : windows)
    {
        Follow(window, changedFiles, changedArt);
    }
    RememberNewArt();
}

void GuiDevTools::RememberNewArt()
{
    for (const std::string& source : ArtOf(m_host.OpenFiles()))
    {
        if (!m_art.contains(source))
        {
            m_art.emplace(source, m_host.ArtStamp(source));
        }
    }
}

void GuiDevTools::ReloadAll()
{
    const std::vector<GuiWindowFiles> windows = m_host.OpenFiles();
    m_log.Info("the skin's {} open windows and their art are read again", windows.size());
    for (const GuiWindowFiles& window : windows)
    {
        Reopen(window.window);
    }
    for (const std::string& source : ArtOf(windows))
    {
        m_host.ReloadArt(source);
    }
}

void GuiDevTools::ToggleDebugger()
{
    static_cast<void>(m_host.ToggleDebugger());
}

void GuiDevTools::Reopen(WindowId window)
{
    const Core::Expected<void, std::string> reopened = m_host.Reopen(window);
    if (!reopened.HasValue())
    {
        m_log.Warning("the window stays as it was: {}", reopened.Error());
    }
}

void GuiDevTools::Follow(const GuiWindowFiles& window, const std::set<std::string>& changedFiles,
                         const std::set<std::string>& changedArt)
{
    // Season1's document tries the skin's again when its art changes; a skin's, when art it lacks does.
    const std::vector<std::string>& reopening = window.fellBack ? window.art : window.failedArt;
    const auto art = std::ranges::find_if(reopening, [&changedArt](const std::string& source)
                                          { return changedArt.contains(source); });
    if (art != reopening.end())
    {
        m_log.Info("{} changed: the window reopens", *art);
        Reopen(window.window);
        return;
    }
    std::optional<std::string> style;
    for (const std::string& file : window.skinFiles)
    {
        if (!changedFiles.contains(file))
        {
            continue;
        }
        // A style sheet read again keeps season1's document; only a reopen tries the skin's again.
        if (!file.ends_with(StyleSheetExtension) || window.fellBack)
        {
            m_log.Info("{} changed: the window reopens", file);
            Reopen(window.window);
            return;
        }
        style = file;
    }
    if (style.has_value())
    {
        Restyle(window.window, *style);
    }
}

void GuiDevTools::Restyle(WindowId window, const std::string& style)
{
    const Core::Expected<void, std::string> restyled = m_host.ReloadStyle(window);
    if (restyled.HasValue())
    {
        m_log.Info("{} changed: the window's style is read again", style);
        return;
    }
    // As Open would: the skin's document does not load with it, and season1's opens in its place.
    m_log.Warning("{} changed and RmlUi warns about it ({}): the window reopens", style, restyled.Error());
    Reopen(window);
}
} // namespace Client::Gui
