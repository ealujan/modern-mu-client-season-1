#pragma once

#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Gui/BubbleWindows.h"
#include "Gui/SkinFiles.h"
#include "Kernel/WorldState.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/HudNoticeScenes.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

// The bubbles' and the signs' season1 documents on one host, and the ports that hand a HUD scene's views to them and
// draw them into the host's list where the port is called (chat Task 11).
namespace Client::Tests
{
// The heads draw no art: only texts.
inline constexpr std::array<std::uint16_t, 0> HeadArtSlots{};

struct HeadDocuments
{
    // `files`, other skin files than the repository's; `letters`, other letters than the fake ones.
    explicit HeadDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                           Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : documents(size, std::move(letters), files)
    {
        windows = documents.OpenWindows<GameGui::BubbleWindows>();
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // The documents in place of `scene`'s own ports. `drawn` and `pieces` hold what they drew in the last frame.
    void Install(HudScene& scene, const BarArt& art)
    {
        scene.world.States().chat.bubblePorts.show = [this, &scene, &art](const Chat::BubblesView& view)
        {
            NoteTheBubbleTexts(scene.tap, view);
            Forget();
            const Render::CanvasTransform on = scene.sprites.ActiveCanvas();
            windows->ShowTheBubbles(view, on);
            documents.list.ClearCommands();
            windows->DrawTheBubbles(on, documents.list);
            Keep(art);
        };
        scene.shopSigns.show = [this, &scene, &art](const PersonalShop::ShopSignsView& view)
        {
            NoteTheSignTexts(scene.tap, view);
            const Render::CanvasTransform on = scene.sprites.ActiveCanvas();
            windows->ShowTheSigns(view, scene.sprites.CurrentColor(), scene.sprites.Blend(), on);
            documents.list.ClearCommands();
            windows->DrawTheSigns(on, documents.list);
            Keep(art);
        };
    }

    void Forget()
    {
        drawn.clear();
        pieces.clear();
    }

    void Keep(const BarArt& art)
    {
        for (DrawnVertex& vertex : GuiVertices(documents.list, documents.store, art))
            drawn.push_back(std::move(vertex));
        for (GuiPiece& piece : PiecesOf(documents.list))
            pieces.push_back(std::move(piece));
    }

    SkinDocuments documents;
    std::unique_ptr<GameGui::BubbleWindows> windows;
    std::vector<DrawnVertex> drawn;
    std::vector<GuiPiece> pieces;
};
} // namespace Client::Tests
