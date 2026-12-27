#pragma once

#include "Core/PixelSize.h"
#include "Gui/SkinFiles.h"
#include "Gui/WorldLabelWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/SkinDocuments.h"
#include "support/WorldLabelScenes.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
// The labels' windows on a host of their own, and what they draw: each text named by its pixels, as the recordings do.
struct WorldLabelDocumentsHost
{
    explicit WorldLabelDocumentsHost(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr,
                                     std::string skin = std::string(Gui::Season1Skin),
                                     Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : skinned(screen, std::move(letters), files, std::move(skin))
    {
        if (skinned.host == nullptr)
            return;
        auto opened = GameGui::WorldLabelWindows::Open(*skinned.host);
        EXPECT_TRUE(opened.HasValue()) << opened.Error();
        if (opened.HasValue())
            windows = std::move(opened).Value();
    }

    std::vector<DrawnVertex> Vertices() const
    {
        return VerticesOf(skinned.list, [this](std::optional<Render::TextureSlot> slot)
                          { return slot.has_value() ? TextNamed(skinned.store, *slot) : std::string(); });
    }

    // The layer of `drawn`'s views shown and drawn alone, as after a flush.
    std::vector<DrawnVertex> Draw(LabelLayer layer, const DrawnLabels& drawn, Core::PixelSize screen)
    {
        const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Projected);
        skinned.list.ClearCommands();
        switch (layer)
        {
        case LabelLayer::Texts:
            windows->ShowTheTexts(drawn.texts, on);
            break;
        case LabelLayer::Names:
            windows->ShowTheNames(drawn.names, on);
            break;
        case LabelLayer::LifeBars:
            windows->ShowTheLifeBars(drawn.bars, on);
            break;
        }
        windows->Draw(static_cast<GameGui::WorldLabelLayer>(layer), on, skinned.list);
        return Vertices();
    }

    // Before the windows, which close on it.
    SkinDocuments skinned;
    std::unique_ptr<GameGui::WorldLabelWindows> windows;
};

// The quads the game draws for `state`: the recorded ones, or none where a stage that stops shows nothing.
[[nodiscard]] inline std::vector<DrawnVertex> ExpectedLabelQuads(const LabelState& state, const RecordedCase& recorded)
{
    return state.name == "piso-sin-nombre" ? std::vector<DrawnVertex>{} : recorded.vertices;
}
} // namespace Client::Tests
