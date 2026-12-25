#pragma once

#include "GameApi.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Ui/CursorView.h"

// The ported drawing of a CursorView (0x5ac2d0), with the blend and the color the batch holds.
namespace Client::Ui
{
// The art of each kind: the slot 0x61ccb0 uploads it in.
[[nodiscard]] GAME_API Render::TextureSlot SlotOf(CursorKind kind);

// The quad of a kind that does not turn: whole, or its quarter with Talk.
[[nodiscard]] GAME_API Render::OriginalQuad CursorViewQuad(const CursorView& view);

GAME_API void DrawCursorView(const CursorView& view, Render::SpriteBatch& sprites);
} // namespace Client::Ui
