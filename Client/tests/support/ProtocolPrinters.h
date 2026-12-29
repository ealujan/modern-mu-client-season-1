#pragma once
// What it brings is used without naming it: GoogleTest finds PrintTo by ADL, and include-cleaner does not see
// that. So every include of this header stays.
// IWYU pragma: always_keep

#include "Protocol/FrontEnd/CharacterList.h"
#include "Session/Dispatcher.h"
#include "Network/PacketFields.h"
#include "support/NetworkPrinters.h"

#include <ostream>

// How GoogleTest prints Client::Protocol's enums in a message: without this, a std::optional<DispatchResult> comes out
// as "(1-byte object <01>)". Like NetworkPrinters.h. And an entry of the character list, with the name's length and
// never the name, like AppPrinters.h's Credentials: it is the player's.
namespace Client::Protocol
{
inline void PrintTo(Client::Session::DispatchResult result, std::ostream* out)
{
    switch (result)
    {
    case Client::Session::DispatchResult::Handled:
        *out << "Handled";
        return;
    case Client::Session::DispatchResult::Unknown:
        *out << "Unknown";
        return;
    case Client::Session::DispatchResult::Malformed:
        *out << "Malformed";
        return;
    }
    *out << "DispatchResult fuera del enum";
}
} // namespace Client::Protocol

namespace Client::Protocol::FrontEnd
{
inline void PrintTo(const CharacterEntry& entry, std::ostream* out)
{
    *out << "CharacterEntry{lugar " << int{entry.slot} << ", nombre de "
         << Network::TextField(entry.name).Bytes().size() << " bytes}";
}
} // namespace Client::Protocol::FrontEnd
