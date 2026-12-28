#pragma once

#include "Core/PixelSize.h"
#include "Gui/MessageWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Ui/MessageViews.h"
#include "support/BarArt.h"
#include "support/ChatScenes.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

// The messages' season1 documents on one host, and the ports that hand the fills' views to them and draw them into the
// host's list at the point of the draw where the port is called (chat Task 7).
namespace Client::Tests
{
struct MessageDocuments
{
    // `skin`: another than season1.
    explicit MessageDocuments(Core::PixelSize size, std::string skin = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, nullptr, std::move(skin))
    {
        windows = documents.OpenWindows<GameGui::MessageWindows>();
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // The ports `scene`'s messages draw through, each layer on the canvas its batch is on; what the documents drew is
    // kept, in order, until the next call of this or of Take.
    Ui::MessagePorts Ports(ChatScene& scene, const BarArt& art)
    {
        drawn.clear();
        pieces.clear();
        Ui::MessagePorts ports;
        ports.show = [this, &scene, &art](Ui::MessageLayer layer, const Ui::MessagesView& view)
        {
            const Render::CanvasTransform on = scene.sprites.ActiveCanvas();
            windows->Show(layer, view, on);
            documents.list.ClearCommands();
            windows->Draw(layer, on, documents.list);
            for (DrawnVertex& vertex : GuiVertices(documents.list, documents.store, art))
                drawn.push_back(std::move(vertex));
            for (GuiPiece& piece : PiecesOf(documents.list))
                pieces.push_back(std::move(piece));
        };
        return ports;
    }

    // The vertices drawn since the last Take.
    [[nodiscard]] std::vector<DrawnVertex> Take()
    {
        std::vector<DrawnVertex> taken;
        taken.swap(drawn);
        return taken;
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::MessageWindows> windows;
    std::vector<DrawnVertex> drawn;
    std::vector<GuiPiece> pieces;
};
} // namespace Client::Tests
