#pragma once

#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "Gui/EventWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

// The event NPC windows' season1 documents on a host, and the port that hands the HUD's view to them and draws it into
// the host's list, at the point of the frame where the HUD calls the port (events Task 4).
namespace Client::Tests
{
// The art the documents draw: the windows' two backgrounds, the button, the serial entry's frame and the close.
inline constexpr std::array<std::uint16_t, 5> EventArtSlots{0x104, 0x105, 0xf0, 0x10f, 0x118};

struct EventWindowsRig
{
    explicit EventWindowsRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                             std::string skinName = std::string(Gui::Season1Skin),
                             Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : screen(size), documents(size, std::move(letters), files, std::move(skinName))
    {
        windows = documents.OpenWindows<GameGui::EventWindows>(documents.log);
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    }

    // The port the HUD's turn gets: the document shown and drawn, as the scene does.
    [[nodiscard]] Events::EventWindowPorts Ports()
    {
        return Events::EventWindowPorts{
            .show = [this](Events::EventWindowLayer layer, const Events::EventWindowViews& views)
            {
                windows->Show(layer, views, Canvas());
                windows->Draw(layer, Canvas(), documents.list);
            }};
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::EventWindows> windows;
};
} // namespace Client::Tests
