#pragma once
// What it brings in is used without naming it: GoogleTest finds PrintTo by ADL, and include-cleaner does not see it.
// So every include of this header stays.
// IWYU pragma: always_keep

#include "FrontEnd/Credentials.h"
#include "Platform/Resolution.h"
#include "FrontEnd/SessionState.h"

#include <ostream>

// How GoogleTest prints the Client::FrontEnd and Client::Session types in a message, like NetworkPrinters.h. The
// Credentials come out with each field's length and never with the text (question 7 of the CL4 plan): without this
// PrintTo, GoogleTest dumps the struct's bytes, and with SSO the password is there.
namespace Client::FrontEnd
{
inline void PrintTo(const Credentials& credentials, std::ostream* out)
{
    *out << "Credentials{cuenta de " << credentials.account.size() << " bytes, clave de " << credentials.password.size()
         << " bytes}";
}
} // namespace Client::FrontEnd

namespace Client::Session
{
inline void PrintTo(SessionState state, std::ostream* out)
{
    switch (state)
    {
    case SessionState::Idle:
        *out << "Idle";
        return;
    case SessionState::ConnectingConnectServer:
        *out << "ConnectingConnectServer";
        return;
    case SessionState::WaitingConnectHello:
        *out << "WaitingConnectHello";
        return;
    case SessionState::WaitingServerList:
        *out << "WaitingServerList";
        return;
    case SessionState::ChoosingServer:
        *out << "ChoosingServer";
        return;
    case SessionState::WaitingServerAddress:
        *out << "WaitingServerAddress";
        return;
    case SessionState::ConnectingGameServer:
        *out << "ConnectingGameServer";
        return;
    case SessionState::WaitingGameHello:
        *out << "WaitingGameHello";
        return;
    case SessionState::WaitingCredentials:
        *out << "WaitingCredentials";
        return;
    case SessionState::WaitingLoginResult:
        *out << "WaitingLoginResult";
        return;
    case SessionState::LoggedIn:
        *out << "LoggedIn";
        return;
    case SessionState::WaitingCharacterList:
        *out << "WaitingCharacterList";
        return;
    case SessionState::ChoosingCharacter:
        *out << "ChoosingCharacter";
        return;
    case SessionState::WaitingCreateResult:
        *out << "WaitingCreateResult";
        return;
    case SessionState::WaitingDeleteResult:
        *out << "WaitingDeleteResult";
        return;
    case SessionState::EnteringWorld:
        *out << "EnteringWorld";
        return;
    case SessionState::InWorld:
        *out << "InWorld";
        return;
    case SessionState::QuitOrdered:
        *out << "QuitOrdered";
        return;
    case SessionState::Failed:
        *out << "Failed";
        return;
    }
    *out << "SessionState fuera del enum";
}

inline void PrintTo(SessionFailure failure, std::ostream* out)
{
    switch (failure)
    {
    case SessionFailure::ConnectServerLost:
        *out << "ConnectServerLost";
        return;
    case SessionFailure::EmptyServerList:
        *out << "EmptyServerList";
        return;
    case SessionFailure::GameServerLost:
        *out << "GameServerLost";
        return;
    case SessionFailure::HelloRejected:
        *out << "HelloRejected";
        return;
    case SessionFailure::VersionMismatch:
        *out << "VersionMismatch";
        return;
    case SessionFailure::CredentialsTooLong:
        *out << "CredentialsTooLong";
        return;
    case SessionFailure::ApplicationFailed:
        *out << "ApplicationFailed";
        return;
    case SessionFailure::NoReply:
        *out << "NoReply";
        return;
    }
    *out << "SessionFailure fuera del enum";
}
} // namespace Client::Session

namespace Client::Platform
{
inline void PrintTo(Resolution resolution, std::ostream* out)
{
    *out << resolution.width << " × " << resolution.height;
}
} // namespace Client::Platform
