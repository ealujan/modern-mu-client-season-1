#pragma once

#include "EngineApi.h"
#include "Render/ModelBatch.h"

// A batch's skinned draws turned into the triangles they stand for, for what cannot skin on the GPU.
namespace Client::Render
{
// Begins `target` with `source`'s pass and replays every command of `source` into it, in order: a skinned command
// through ExpandSkinned, any other as it is. The target merges ranges as ModelBatch merges triangles, so a batch
// without skinned draws comes out equal and one with them comes out as if its triangles had been written. A skinned
// draw that cannot be expanded (a bone its palette does not have) is left out. `target`'s own state, fog and texture
// env mode are not those of `source`.
ENGINE_API void ExpandSkinnedDraws(const ModelBatch& source, ModelBatch& target);
} // namespace Client::Render
