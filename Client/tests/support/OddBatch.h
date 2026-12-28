#pragma once

#include "Core/IClock.h"
#include "Render/BlendMode.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "support/RecordingFrameTarget.h"

#include <array>

// The batch as something else could have left it, for the tests that what draws with it sets its own state.
namespace Client::Tests
{
inline constexpr std::array OddBlends{Render::BlendMode::Opaque, Render::BlendMode::Additive, Render::BlendMode::Alpha};

inline void LeaveTheBatchOdd(Render::SpriteBatch& batch, Render::BlendMode blend)
{
    batch.SetBlend(blend);
    batch.SetColor(Render::Color{.red = 0.25f, .green = 0.5f, .blue = 0.75f, .alpha = 0.5f});
}

// The same in a frame of its own, thrown away: the target's next one finds the batch so.
inline void LeaveTheBatchOdd(RecordingFrameTarget& target, Render::BlendMode blend)
{
    LeaveTheBatchOdd(target.BeginFrame(Core::Duration{}).sprites, blend);
    target.Discard();
}
} // namespace Client::Tests
