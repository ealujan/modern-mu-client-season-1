#pragma once

#include "GameApi.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Session/MapServerMove.h"
#include "Protocol/Session/ServerList.h"
#include "FrontEnd/ServerAddress.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// What the session keeps of the login, the server list and the selection between packets: FrontEnd's handlers (In/)
// and requests (Out/) read and write it, and the scenes read it through the session.
namespace Client::FrontEnd
{
struct LoginFlow
{
    std::vector<Protocol::Session::ServerEntry> serverList;
    std::optional<std::uint16_t> chosenServer;
    std::optional<FrontEnd::ServerAddress> gameServer;
    std::optional<std::uint8_t> loginResult;
    // DAT_057678bc, the player's key (ServerSession::PlayerIndex).
    std::uint16_t playerIndex = 0;
    // [0x5767928] not 0: 0x641cf5 sets it to 1 when the login goes out, and 0x4c2f46 and 0x642810 set it back to 0
    // (here, Start). With it, the B1 00 connects to the other server and the F1 00 takes 0x4c1e2c's path.
    bool loginSent = false;
    // 0x576792c: the login's account, which comes back in the B1 01. It does not go to the log.
    std::string account;
    // +4 and +0x18 of 0x6eed7c's object: the last B1 00 (0x412aa0), until Start (0x4129d0 from 0x4c2f4c).
    std::optional<Protocol::Session::MapServerMove> mapServerMove;
    std::optional<Protocol::FrontEnd::CharacterList> characters;
    std::optional<std::uint8_t> chosenSlot; // a slot of `characters`
    std::optional<std::uint8_t> createResult;
    std::optional<std::uint8_t> deleteResult;
    std::optional<std::uint8_t> deletingSlot; // the slot of the F3 02 that went out
};

// A new round from the ConnectServer forgets all but the player's key.
void ForgetTheRound(LoginFlow& flow);

[[nodiscard]] GAME_API const Protocol::FrontEnd::CharacterEntry* ChosenCharacter(const LoginFlow& flow);
} // namespace Client::FrontEnd
