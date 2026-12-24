#include "Gui/OptionsSettings.h"

#include <cstdint>

namespace Client::GameGui
{
void ApplyOption(OptionsSettings& settings, const OptionsEvent& event)
{
    switch (event.kind)
    {
    case OptionsEvent::Kind::AutoAttack:
        settings.autoAttack = event.value != 0;
        return;
    case OptionsEvent::Kind::NoticeSound:
        settings.noticeSound = event.value != 0;
        return;
    case OptionsEvent::Kind::SlidesOn:
        settings.slidesOn = event.value != 0;
        return;
    case OptionsEvent::Kind::Volume:
        settings.volume = event.value;
        return;
    case OptionsEvent::Kind::GlowDetail:
        // 0x64480a: the value's low byte.
        settings.glowDetail = static_cast<std::uint8_t>(event.value & 0xff);
        return;
    }
}
} // namespace Client::GameGui
