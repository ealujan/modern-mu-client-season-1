#pragma once

#include "EngineApi.h"
#include "Render/ModelBatch.h"

namespace Client::Render
{
// What a Draw command sets before it draws, every axis resolved: the state's own where it is set, ModelBlend's legacy
// profile where it is left unset (culling for Opaque and Shadow, depth write for Opaque and Alpha, the alpha test for
// Alpha, texturing on). A Draw sets every switch, so the partial operations before it never reach a draw.
struct ModelDrawSwitches
{
    bool cull = false;
    bool depthTest = false;
    bool depthWrite = false;
    bool alphaTest = false;
    bool texture2d = false;
    // GL_TEXTURE_ENV_MODE is GL_ADD.
    bool textureAdd = false;

    friend bool operator==(const ModelDrawSwitches&, const ModelDrawSwitches&) = default;
};

[[nodiscard]] ENGINE_API ModelDrawSwitches SwitchesOf(const ModelDrawCommand& command);
} // namespace Client::Render
