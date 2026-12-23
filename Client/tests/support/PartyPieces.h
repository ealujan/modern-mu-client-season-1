#pragma once

#include "Hud/CommandsView.h"
#include "Hud/GameCommandsWindow.h"
#include "Party/GamePartyWindow.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Social/DuelView.h"
#include "Social/GameSocialDrawing.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/PartyScenes.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string_view>

// A state of PartyScenes.h drawn by the HUD's function of its piece, as the HUD calls it at its point of the frame
// (social Task 3): with the ports of the documents, or without, which only fill and leave the batch.
namespace Client::Tests
{
struct PartyPortsSet
{
    Party::PartyPorts party;
    Hud::CommandsPorts commands;
    Social::DuelPorts duel;
};

inline std::string_view PieceName(PartyPiece piece)
{
    switch (piece)
    {
    case PartyPiece::Window:
        return "window";
    case PartyPiece::List:
        return "list";
    case PartyPiece::Life:
        return "life";
    case PartyPiece::Commands:
        return "commands";
    case PartyPiece::Score:
        return "score";
    case PartyPiece::Request:
        return "request";
    }
    return "?";
}

// The canvas the HUD draws the piece on: the request's and the score's stage is the Hud's, the others' the Right's.
inline Render::Canvas CanvasOfPiece(PartyPiece piece)
{
    return piece == PartyPiece::Request || piece == PartyPiece::Score ? Render::Canvas::Hud : Render::Canvas::Right;
}

// The state's piece, drawn by the HUD's function with `ports` (none for the HUD's own, which fills and leaves).
inline void DrawThePiece(PartyScene& scene, const PartyState& state, PartyPortsSet* ports = nullptr)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = PartyContextOf(scene);
    const Ui::HudCanvasScope canvas(context, CanvasOfPiece(state.piece));
    constexpr std::int32_t PartyLeft = 0x1c2;
    switch (state.piece)
    {
    case PartyPiece::Window:
    case PartyPiece::List:
        ASSERT_TRUE(Party::DrawThePartyWindow(context, panels, PartyLeft, 0, ports != nullptr ? &ports->party : nullptr)
                        .HasValue());
        return;
    case PartyPiece::Life:
        ASSERT_TRUE(Party::DrawThePartyLife(context, ports != nullptr ? &ports->party : nullptr).HasValue());
        return;
    case PartyPiece::Commands:
        ASSERT_TRUE(Hud::DrawTheCommandsWindow(context, ports != nullptr ? &ports->commands : nullptr).HasValue());
        return;
    case PartyPiece::Score:
        Social::DrawTheDuelScore(context, panels, ports != nullptr ? &ports->duel : nullptr);
        return;
    case PartyPiece::Request:
        ASSERT_TRUE(Social::DrawTheDuelRequest(context, ports != nullptr ? &ports->duel : nullptr).HasValue());
        return;
    }
}
} // namespace Client::Tests
