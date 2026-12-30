#include "Actors/In/PkLevelReply.h"
#include "Actors/ActorName.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Protocol/Player/PkLevel.h"
#include "Kernel/ActorState.h"
#include "Kernel/IOnScreenMessages.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Crt/SprintfFormat.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Actors::In
{
namespace
{
// 0x4d3b89: from 6, +0x1d6 at 1 (JC: unsigned).
constexpr std::uint8_t MurdererLevel = 6;
// 0x76e0c90, 0x76e0dbc, 0x76e0ee8, 0x76e1014 and 0x76e1140.
constexpr std::size_t HeroText = 487;
constexpr std::size_t CommonerText = 488;
constexpr std::size_t WarnedText = 489;
constexpr std::size_t MurdererText = 490;
constexpr std::size_t MurdererTailText = 491;
// 0x6c843c and 0x6c8444, from the .data: both are "%s %d%s".
constexpr std::string_view MurdererFormat = "%s %d%s";
// [EBP − 0x20]: the stack buffer of the sprintf of 5 and 6.
constexpr std::size_t MurdererBuffer = 0x20;

Core::Expected<std::string_view, std::string> TextOf(const Kernel::WorldEntryResources& resources, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(resources.texts, index);
    if (!text)
        return Core::Unexpected(std::format("0x4d3b50: falta el texto {} de Text.bmd", index));
    return *text;
}

// 0x4d3c04..0x4d3c19 and 0x4d3c55..0x4d3c6a: sprintf(buffer, "%s %d%s", 490, 1 or 2, 491).
Core::Expected<std::string, std::string> MurdererLine(const Kernel::WorldEntryResources& resources, std::int32_t count,
                                                      std::string_view where)
{
    const auto head = TextOf(resources, MurdererText);
    if (!head.HasValue())
        return Core::Unexpected(head.Error());
    const auto tail = TextOf(resources, MurdererTailText);
    if (!tail.HasValue())
        return Core::Unexpected(tail.Error());
    std::string line = Crt::Sprintf(MurdererFormat, head.Value(), count, tail.Value());
    if (Ui::PassesTheBuffer(resources.texts, Core::LettersIn(line), MurdererBuffer))
        return Core::Unexpected(std::format("{}: \"{}\" ocupa {} bytes con su '\\0' y el buffer de la pila tiene 0x20: "
                                            "lo que no entra la pisa",
                                            where, line, Core::LettersIn(line) + 1));
    return line;
} // namespace Client::Actors::In
} // namespace

Core::Expected<void, std::string> ApplyPkLevel(const Protocol::Player::PkLevel& packet,
                                               const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    // 0x4d3b6c..0x4d3ba7: 0x5110d0(key) without looking at the result.
    Kernel::ActorState& actor = world.Actors()[Kernel::ActorWithKey(world, packet.key)];
    actor.pk = packet.level;
    actor.level = packet.level < MurdererLevel ? 0 : 1;
    // 0x4d3ba7..0x4d3bb6: the table 0x4d3ca8 from 1 to 6; 0 and from 7 on, nothing else.
    std::string text;
    std::int32_t type = Ui::SystemMessage;
    switch (packet.level)
    {
    case 1:
    case 2:
    case 3:
    {
        const auto read = TextOf(resources, packet.level == 3 ? CommonerText : HeroText);
        if (!read.HasValue())
            return Core::Unexpected(read.Error());
        text = read.Value();
        break;
    }
    case 4:
    {
        const auto read = TextOf(resources, WarnedText);
        if (!read.HasValue())
            return Core::Unexpected(read.Error());
        text = read.Value();
        type = Ui::ErrorMessage;
        break;
    }
    case 5:
    case MurdererLevel:
    {
        auto line = MurdererLine(resources, packet.level == 5 ? 1 : 2, packet.level == 5 ? "0x4d3c19" : "0x4d3c6a");
        if (!line.HasValue())
            return Core::Unexpected(std::move(line).Error());
        text = std::move(line).Value();
        type = Ui::ErrorMessage;
        break;
    }
    default:
        return {};
    }
    if (resources.onScreenMessages == nullptr)
        return Core::Unexpected(std::string("0x4d3bf6: 0x555190 without the on-screen messages"));
    // 0x4d3bd7..0x4d3bf6: 0x5110d0(key) again, and 0x555190(+0x1d9 of that character, text, type).
    const std::string name = ChatNameOf(world.Actors()[Kernel::ActorWithKey(world, packet.key)]);
    return resources.onScreenMessages->Add(name, text, type);
}
} // namespace Client::Actors::In
