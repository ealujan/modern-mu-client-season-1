#pragma once

#include "Chat/ChatViews.h"
#include "Core/PixelSize.h"
#include "Gui/ChatWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The chat's season1 documents on one host, and the ports that hand the HUD's views to them and draw them into the
// host's list at the point of the frame where the HUD calls the port (chat Task 5).
namespace Client::Tests
{
// Stage 17's canvas for the log.
inline Render::Canvas ChatCanvasOf(const Chat::ChatViews& views)
{
    return views.log.framed ? Render::Canvas::Left : Render::Canvas::LeftTop;
}

struct ChatDocuments
{
    // `input`: the canvas the input's document goes on, the HUD's in the game (GameSceneChat); a scene's frame without
    // the Hud scope draws its input on the batch's own, the stretched one.
    // `skin`: another than season1.
    explicit ChatDocuments(Core::PixelSize size, Render::Canvas input = Render::Canvas::Hud,
                           std::string skin = std::string(Gui::Season1Skin))
        : screen(size), inputCanvas(input), documents(size, SkinDocuments::FakeLetters, nullptr, std::move(skin))
    {
        windows = documents.OpenWindows<GameGui::ChatWindows>();
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    [[nodiscard]] Render::CanvasTransform On(Chat::ChatLayer layer, const Chat::ChatViews& views) const
    {
        return Render::ScreenLayout::For(screen).Transform(layer == Chat::ChatLayer::Input ? inputCanvas
                                                                                           : ChatCanvasOf(views));
    }

    // The ports the scene's HUD gets; each `show` keeps in `drawn` what its document drew, named with `art`.
    Chat::ChatPorts Ports(const BarArt& art)
    {
        drawn = {};
        pieces = {};
        Chat::ChatPorts ports;
        ports.place = [this](const Chat::ChatViews& views, Chat::ChatLayer layer)
        { return windows->Place(views, layer, On(layer, views)); };
        ports.show = [this, &art](Chat::ChatLayer layer, const Chat::ChatViews& views)
        {
            const Render::CanvasTransform on = On(layer, views);
            windows->Show(layer, views, on);
            documents.list.ClearCommands();
            windows->Draw(layer, on, documents.list);
            drawn[static_cast<std::size_t>(layer)] = GuiVertices(documents.list, documents.store, art);
            pieces[static_cast<std::size_t>(layer)] = PiecesOf(documents.list);
        };
        return ports;
    }

    [[nodiscard]] const std::vector<DrawnVertex>& Drawn(Chat::ChatLayer layer) const
    {
        return drawn[static_cast<std::size_t>(layer)];
    }

    // The GUI commands the layer's document drew, to draw them again through a backend's frame.
    [[nodiscard]] const std::vector<GuiPiece>& Pieces(Chat::ChatLayer layer) const
    {
        return pieces[static_cast<std::size_t>(layer)];
    }

    Core::PixelSize screen;
    Render::Canvas inputCanvas;
    SkinDocuments documents;
    std::unique_ptr<GameGui::ChatWindows> windows;
    std::array<std::vector<DrawnVertex>, 2> drawn;
    std::array<std::vector<GuiPiece>, 2> pieces;
};
} // namespace Client::Tests
