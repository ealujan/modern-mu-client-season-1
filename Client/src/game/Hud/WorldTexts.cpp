#include "Hud/WorldTexts.h"

#include "Core/Expected.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/GameProjection.h"
#include "Ui/HudText.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldTextQueue.h"

#include <glm/ext/vector_float3.hpp>

#include <cstring>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
// 0x438434: the entry's z plus 370 (0x6b8b88).
constexpr double AboveThePosition = 370.0;
// 0x4384a3..0x4384b0: the background and the text.
constexpr Render::Text::TextColors WorldTextColors{.text = Render::PackedColor{0xffc8e6ffu},
                                                   .background = Render::PackedColor{0xff000064u}};
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// strlen over the entry's 64 bytes: 0x4381f0 copies the 64 it is passed, with its '\0' inside.
std::string_view TextOf(const Kernel::WorldText& entry)
{
    const void* end = std::memchr(entry.text.data(), 0, entry.text.size());
    const std::size_t length = end != nullptr
                                   ? static_cast<std::size_t>(static_cast<const char*>(end) - entry.text.data())
                                   : entry.text.size();
    return {entry.text.data(), length};
}

Core::Expected<void, std::string> DrawOne(WorldTextDrawContext& context, const Kernel::WorldText& entry)
{
    if (context.projection == nullptr)
        return Core::Unexpected(std::string("0x438455: un texto 3D sin la proyección del pase del mundo (0x6203c0)"));
    // 0x438434..0x43843d: fld of the z, fadd of the float and fstp to float.
    const glm::vec3 point{entry.position.x, entry.position.y,
                          static_cast<float>(static_cast<double>(entry.position.z) + AboveThePosition)};
    const auto projected = Kernel::ProjectGamePoint(*context.projection, point);
    if (!projected.HasValue())
        return Core::Unexpected(projected.Error());
    // 0x438460..0x438469: both signed.
    if (projected.Value().x < 0 || projected.Value().y < 0)
        return {};
    // 0x43846b..0x438494: SelectObject with the bold font; the GetTextExtentPointA here is not used.
    context.hud.dcFont = Render::Text::FontKind::Bold;
    context.hud.textColors = WorldTextColors;
    Ui::DrawHudCentered(context.text, context.sprites.Screen(), context.hud, projected.Value().x, projected.Value().y,
                        TextOf(entry));
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheWorldTexts(WorldTextDrawContext& context)
{
    // 0x4383f6..0x438405.
    context.sprites.SetColor(White);
    if (context.projecting)
    {
        for (const Kernel::WorldText& entry : context.queue)
        {
            if (auto drawn = DrawOne(context, entry); !drawn.HasValue())
                return drawn;
        }
        return {};
    }
    // 0x43840b..0x438584: the front one and pop_front, until it is empty (0x69eff0 frees each block on passing it).
    while (!context.queue.empty())
    {
        const Kernel::WorldText entry = context.queue.front();
        context.queue.pop_front();
        if (auto drawn = DrawOne(context, entry); !drawn.HasValue())
            return drawn;
    }
    return {};
}
} // namespace Client::Hud
