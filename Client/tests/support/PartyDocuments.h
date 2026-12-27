#pragma once

#include "Core/PixelSize.h"
#include "Gui/CommandsWindows.h"
#include "Gui/DuelWindows.h"
#include "Gui/PartyWindows.h"
#include "Gui/SkinFiles.h"
#include "Hud/CommandsView.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Social/DuelView.h"
#include "support/PartyPieces.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

// The party's, the commands' and the duel's documents (season1's, or another skin's) on one host, and the ports that
// hand the HUD's views to them and draw them into the host's list, at the point of the frame where the HUD calls the
// port (social Task 3).
namespace Client::Tests
{
inline Render::CanvasTransform CanvasFor(Core::PixelSize screen, Render::Canvas canvas)
{
    return Render::ScreenLayout::For(screen).Transform(canvas);
}

// The pixel a reference point falls in on `canvas`, as the host's mouse takes it.
inline glm::vec2 PixelOf(const Render::CanvasTransform& canvas, glm::vec2 reference)
{
    return {std::floor(canvas.X(reference.x)), std::floor(canvas.Y(reference.y))};
}

struct PartyDocuments
{
    // `files` and `skin`: other skin files than the repository's (a rule appended) and another skin than season1.
    explicit PartyDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                            std::string skin = std::string(Gui::Season1Skin))
        : screen(size), documents(size, SkinDocuments::FakeLetters, files, std::move(skin))
    {
        party = documents.OpenWindows<GameGui::PartyWindows>();
        commands = documents.OpenWindows<GameGui::CommandsWindows>();
        duel = documents.OpenWindows<GameGui::DuelWindows>();
    }

    [[nodiscard]] bool Opened() const
    {
        return party != nullptr && commands != nullptr && duel != nullptr;
    }

    // The ports the scene's HUD gets; the duel's zones read `mouse` (a reference point) as the game's pointer.
    PartyPortsSet Ports(const glm::vec2& mouse)
    {
        const Render::CanvasTransform right = CanvasFor(screen, Render::Canvas::Right);
        const Render::CanvasTransform hud = CanvasFor(screen, Render::Canvas::Hud);
        PartyPortsSet ports;
        ports.party.place = [this, right](const Party::PartyView& view) { return party->Place(view, right); };
        ports.party.show = [this, right](Party::PartyLayer layer, const Party::PartyView& view)
        {
            party->Show(layer, view, right);
            party->Draw(layer, right, documents.list);
        };
        ports.commands.place = [this, right](const Hud::CommandsView& view) { return commands->Place(view, right); };
        ports.commands.show = [this, right](const Hud::CommandsView& view)
        {
            commands->Show(view, right);
            commands->Draw(right, documents.list);
        };
        ports.duel.inZone = [this, hud, mouse](std::string_view zone)
        {
            duel->Place(hud);
            static_cast<void>(documents.host->MouseMove(PixelOf(hud, mouse)));
            return duel->InZone(zone);
        };
        ports.duel.show = [this, hud](Social::DuelLayer layer, const Social::DuelView& view)
        {
            duel->Show(layer, view, hud);
            duel->Draw(layer, hud, documents.list);
        };
        return ports;
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::PartyWindows> party;
    std::unique_ptr<GameGui::CommandsWindows> commands;
    std::unique_ptr<GameGui::DuelWindows> duel;
};
} // namespace Client::Tests
