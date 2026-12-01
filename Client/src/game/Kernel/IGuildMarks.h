#pragma once

#include "Core/Expected.h"
#include "Render/TextureSlot.h"

#include <cstdint>
#include <string>

namespace Client::Kernel
{
struct GuildDirectory;

// 0x5f16a0 for the drawers: paints the mark and gives the slot where it landed, for the quad that follows. The guild's
// textures implement it (Guild::GuildMarkTextures); the characters' drawing and the HUD's guild windows ask it.
class IGuildMarks
{
public:
    virtual ~IGuildMarks() = default;

    [[nodiscard]] virtual Core::Expected<Render::TextureSlot, std::string>
    Upload(const GuildDirectory& guild, std::int32_t index, bool clearBackground) = 0;
    // 0x5f1bb0: paints the color's square and gives its slot (Render::FirstGuildSwatchTextureSlot + color).
    [[nodiscard]] virtual Core::Expected<Render::TextureSlot, std::string> UploadSwatch(std::int32_t color) = 0;
    // 0x5f16a0 from row `row` of the union list (0x46e09f): paints the mark like Upload, but uploads it to the row's
    // slot (Render::FirstGuildUnionMarkTextureSlot + row), so each row of the batch sees its own (P-C289). It stops
    // with a row outside the 6.
    [[nodiscard]] virtual Core::Expected<Render::TextureSlot, std::string>
    UploadToTheUnionRow(const GuildDirectory& guild, std::int32_t index, bool clearBackground, std::int32_t row) = 0;
};
} // namespace Client::Kernel
