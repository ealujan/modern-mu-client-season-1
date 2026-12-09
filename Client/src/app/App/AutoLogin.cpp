#include "App/AutoLogin.h"

#include "FrontEnd/Credentials.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/Log.h"

#include <chrono>
#include <cstdlib>
#include <utility>

namespace Client::App
{
AutoLogin::AutoLogin(Session::ServerSession& session, FrontEnd::Credentials credentials, Core::Log& log)
    : m_session(session), m_credentials(std::move(credentials)), m_log(log)
{
    if (const char* hold = std::getenv("MURET_SPIKE_HOLD_LOGIN"))
    {
        const long seconds = std::strtol(hold, nullptr, 10);
        if (seconds > 0)
            m_hold = std::chrono::seconds(seconds);
    }
}

bool AutoLogin::HeldLongEnough(std::optional<std::chrono::steady_clock::time_point>& seen, const char* what)
{
    if (m_hold.count() == 0)
        return true;
    const auto now = std::chrono::steady_clock::now();
    if (!seen)
    {
        seen = now;
        m_log.Info("spike: holds {} for {} ms", what, m_hold.count());
    }
    return now - *seen >= m_hold;
}

void AutoLogin::Poll()
{
    if (m_session.StartCount() != m_round.start)
    {
        m_round = Round{.start = m_session.StartCount()};
    }
    switch (m_session.State())
    {
    case FrontEnd::SessionState::ChoosingServer:
        Choose();
        return;
    case FrontEnd::SessionState::WaitingCredentials:
        Submit();
        return;
    case FrontEnd::SessionState::Idle:
    case FrontEnd::SessionState::ConnectingConnectServer:
    case FrontEnd::SessionState::WaitingConnectHello:
    case FrontEnd::SessionState::WaitingServerList:
    case FrontEnd::SessionState::WaitingServerAddress:
    case FrontEnd::SessionState::ConnectingGameServer:
    case FrontEnd::SessionState::WaitingGameHello:
    case FrontEnd::SessionState::WaitingLoginResult:
    case FrontEnd::SessionState::LoggedIn:
    case FrontEnd::SessionState::WaitingCharacterList:
    case FrontEnd::SessionState::ChoosingCharacter:
    case FrontEnd::SessionState::WaitingCreateResult:
    case FrontEnd::SessionState::WaitingDeleteResult:
    case FrontEnd::SessionState::EnteringWorld:
    case FrontEnd::SessionState::InWorld:
    case FrontEnd::SessionState::QuitOrdered:
    case FrontEnd::SessionState::Failed:
        return;
    }
}

void AutoLogin::Choose()
{
    if (!m_round.chose)
    {
        // An empty list does not reach ChoosingServer: the session fails with EmptyServerList.
        if (m_session.ServerList().empty())
        {
            return;
        }
        if (!HeldLongEnough(m_round.choiceSeen, "the server choice"))
        {
            return;
        }
        m_log.Info("--auto-login elige el primero de la lista");
        m_round.chose = true;
        m_session.ChooseServer(m_session.ServerList().front().code);
        return;
    }
    if (!m_round.warnedChoice)
    {
        m_log.Warning("--auto-login ya eligió un servidor y estaba ocupado: la elección queda para la lista");
        m_round.warnedChoice = true;
    }
}

void AutoLogin::Submit()
{
    if (!m_round.submitted)
    {
        if (!HeldLongEnough(m_round.submitSeen, "the account"))
        {
            return;
        }
        m_log.Info("--auto-login manda la cuenta y la clave del entorno");
        m_round.submitted = true;
        // A copy: the session wipes what it takes, and the next round needs the password again.
        m_session.SubmitCredentials(FrontEnd::Credentials(m_credentials));
        return;
    }
    if (!m_round.warnedSubmit)
    {
        m_log.Warning("--auto-login ya mandó la cuenta y la clave, y el login se rechazó: la cuenta queda para "
                      "la ventana");
        m_round.warnedSubmit = true;
    }
}
} // namespace Client::App
