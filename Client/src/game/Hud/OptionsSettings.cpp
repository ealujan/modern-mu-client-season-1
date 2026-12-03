#include "Hud/OptionsSettings.h"

#include "Kernel/WorldState.h"
#include "FrontEnd/OptionsWindow.h"
#include "Chat/ChatRuntime.h"
#include "Ui/GameUiState.h"

namespace Client::Hud
{
FrontEnd::OptionsSettings OptionsSettingsOf(const Kernel::WorldState& world, const Chat::ChatRuntime& chat)
{
    return FrontEnd::OptionsSettings{.autoAttack = world.GameUi().autoAttack,
                                     .noticeSound = chat.noticeSound,
                                     .slidesOn = chat.slidesOn,
                                     .volume = world.GameUi().volume,
                                     .glowDetail = world.GameUi().glowDetail};
}

void ApplyOption(Kernel::WorldState& world, Chat::ChatRuntime& chat, const FrontEnd::OptionsEvent& event)
{
    FrontEnd::OptionsSettings settings = OptionsSettingsOf(world, chat);
    FrontEnd::ApplyOption(settings, event);
    Ui::GameUiState& ui = world.GameUi();
    ui.autoAttack = settings.autoAttack;
    chat.noticeSound = settings.noticeSound;
    chat.slidesOn = settings.slidesOn;
    ui.volume = settings.volume;
    ui.glowDetail = settings.glowDetail;
}
} // namespace Client::Hud
