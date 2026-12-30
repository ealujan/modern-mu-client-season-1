#pragma once

#include "Assets/ArtSampling.h"
#include "Core/Environment.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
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
#include <optional>
#include <string>
#include <utility>

// A family's documents (season1's, or another skin's) open in a GUI host over the repository's skins and Data, with the
// fake rasterizer's letters (6 columns, 13 rows) for their helps, or other letters of that size (CodedLetters)
// (interface step 6, S3).
namespace Client::Tests
{
// The language of the documents' words, if set ("es"): the example skin's tests of whole texts run in each one
// (tests/gui/CMakeLists.txt).
inline constexpr const char* SkinLanguageVariable = "MU_CLIENT_SKIN_LANGUAGE";

inline Render::CanvasTransform HudOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
}

struct SkinDocuments
{
    // `files`, other skin files than the repository's (a rule appended to a skin's RCSS, or a skin of a test's own),
    // and the `skin` they hold.
    explicit SkinDocuments(Core::PixelSize screen, Render::Frame::RasterizerFactory letters = FakeLetters,
                           const Gui::ISkinFiles* files = nullptr, std::string skinName = std::string(Gui::Season1Skin))
        : screenOf(screen)
    {
        auto created = Gui::GuiHost::Create(Gui::GuiServices{.textures = store,
                                                             .clock = clock,
                                                             .log = log,
                                                             .dataRoot = RepoDataDir(),
                                                             .skins = files != nullptr ? *files : skins,
                                                             .skin = std::move(skinName),
                                                             .fonts = std::move(letters),
                                                             .artSampling = Assets::SamplingOfArt},
                                            screen);
        if (!created.HasValue())
        {
            ADD_FAILURE() << created.Error();
            return;
        }
        host = std::move(created).Value();
        if (const std::optional<std::string> language = Core::ReadEnvironmentVariable(SkinLanguageVariable))
            host->SetLanguage(*language);
    }

    // A family's windows (`Windows::Open(host)`, as GameGui::BarWindows has) opened on the host: none, with a failure,
    // when the host or the documents do not open.
    // `extra` goes after the host, for a family that opens with more (the guild's log).
    template <typename Windows, typename... Extra> [[nodiscard]] std::unique_ptr<Windows> OpenWindows(Extra&... extra)
    {
        if (host == nullptr)
            return nullptr;
        auto opened = Windows::Open(*host, extra...);
        if (!opened.HasValue())
        {
            ADD_FAILURE() << opened.Error();
            return nullptr;
        }
        return std::move(opened).Value();
    }

    static Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    FakeLetters(const Render::ScreenLayout& /*layout*/)
    {
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<FakeGlyphRasterizer>());
    }

    // The screen they were opened for.
    Core::PixelSize screenOf;
    FakeTextureStore store;
    FakeClock clock;
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Gui::FolderSkinFiles skins{RepoDataDir().parent_path() / "Interface"};
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList list;
    std::unique_ptr<Gui::GuiHost> host;
};
} // namespace Client::Tests
