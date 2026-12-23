#pragma once

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "support/FakeClock.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The bar's documents (season1's, or another skin's) open in a GUI host over the repository's skins and Data, with the
// fake rasterizer's letters (6 columns, 13 rows) for their helps, or other letters of that size (CodedLetters).
namespace Client::Tests
{
inline Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

struct BarDocuments
{
    explicit BarDocuments(Core::PixelSize screen, Render::Frame::RasterizerFactory letters = FakeLetters,
                          std::string_view skin = Gui::Season1Skin)
    {
        auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = store,
                                                             .clock = clock,
                                                             .log = log,
                                                             .dataRoot = RepoDataDir(),
                                                             .skins = skins,
                                                             .skin = std::string(skin),
                                                             .fonts = std::move(letters)},
                                            screen);
        if (!created.HasValue())
        {
            ADD_FAILURE() << created.Error();
            return;
        }
        host = std::move(created).Value();
        auto opened = GameGui::BarWindows::Open(*host);
        if (!opened.HasValue())
        {
            ADD_FAILURE() << opened.Error();
            return;
        }
        windows = std::move(opened).Value();
    }

    static Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    FakeLetters(const Render::ScreenLayout& /*layout*/)
    {
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<FakeGlyphRasterizer>());
    }

    FakeTextureStore store;
    FakeClock clock;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Gui::FolderSkinFiles skins{RepoDataDir().parent_path() / "Interface"};
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList list;
    std::unique_ptr<Gui::GuiHost> host;
    std::unique_ptr<GameGui::BarWindows> windows;
};
} // namespace Client::Tests
