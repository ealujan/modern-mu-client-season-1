#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>

// The GUI host as Main makes it, over the repository's skins and Data, for the scenes that open the options panel.
namespace Client::Tests
{
struct OptionsPanelHost
{
    explicit OptionsPanelHost(Core::PixelSize screen)
    {
        auto created = Gui::GuiHost::Create(
            Gui::GuiServices{.textures = store, .clock = clock, .log = log, .dataRoot = RepoDataDir(), .skins = skins},
            screen);
        EXPECT_TRUE(created.HasValue()) << created.Error();
        if (created.HasValue())
            host = std::move(created).Value();
    }

    // Whether the options panel's document is open.
    [[nodiscard]] bool PanelOpen() const
    {
        return std::ranges::any_of(host->OpenFiles(),
                                   [](const Gui::GuiWindowFiles& window)
                                   {
                                       return std::ranges::any_of(window.skinFiles, [](const std::string& file)
                                                                  { return file.ends_with("opciones.rml"); });
                                   });
    }

    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    FakeClock clock;
    FakeTextureStore store;
    Gui::FolderSkinFiles skins{RepoDataDir().parent_path() / "Interface"};
    std::unique_ptr<Gui::GuiHost> host;
};
} // namespace Client::Tests
