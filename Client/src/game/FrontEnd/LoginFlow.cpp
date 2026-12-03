#include "FrontEnd/LoginFlow.h"

#include "Protocol/FrontEnd/CharacterList.h"

#include <algorithm>

namespace Client::FrontEnd
{
void ForgetTheRound(LoginFlow& flow)
{
    flow.serverList.clear();
    flow.chosenServer.reset();
    flow.gameServer.reset();
    flow.loginResult.reset();
    flow.characters.reset();
    flow.createResult.reset();
    flow.deleteResult.reset();
    flow.deletingSlot.reset();
    flow.chosenSlot.reset();
    flow.loginSent = false;
    flow.account.clear();
    flow.mapServerMove.reset();
    // 0x6349e5, 0x64282a and 0x4c2f40: the round starts with the state at 0.
    flow.accountReplyState.reset();
}

const Protocol::FrontEnd::CharacterEntry* ChosenCharacter(const LoginFlow& flow)
{
    if (!flow.characters || !flow.chosenSlot)
    {
        return nullptr;
    }
    const auto& characters = flow.characters->characters;
    const auto chosen = std::ranges::find(characters, *flow.chosenSlot, &Protocol::FrontEnd::CharacterEntry::slot);
    return chosen == characters.end() ? nullptr : &*chosen;
}
} // namespace Client::FrontEnd
