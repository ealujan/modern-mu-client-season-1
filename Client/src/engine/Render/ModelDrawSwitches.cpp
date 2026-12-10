#include "Render/ModelDrawSwitches.h"

#include "Render/ModelBatch.h"
#include "Render/TextureEnvMode.h"

namespace Client::Render
{
ModelDrawSwitches SwitchesOf(const ModelDrawCommand& command)
{
    const ModelDrawState& state = command.state;
    const bool legacyCull = state.blend == ModelBlend::Opaque || state.blend == ModelBlend::Shadow;
    const bool legacyWrite = state.blend == ModelBlend::Opaque || state.blend == ModelBlend::Alpha;
    return ModelDrawSwitches{.cull = state.cullEnabled.value_or(legacyCull),
                             .depthTest = state.depthTest,
                             .depthWrite = state.depthWrite.value_or(legacyWrite),
                             .alphaTest = state.alphaTest.value_or(state.blend == ModelBlend::Alpha),
                             .texture2d = state.texture2d.value_or(true),
                             .textureAdd = command.textureEnv == TextureEnvMode::Add};
}
} // namespace Client::Render
