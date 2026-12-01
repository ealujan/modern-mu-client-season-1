#include "FrontEnd/In/CharacterReplies.h"

#include "FrontEnd/CharacterEvent.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Network/Packet.h"
#include "Protocol/FrontEnd/CharacterCreate.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelect.h"
#include "Protocol/Items/InventoryList.h"
#include "Protocol/Session/Login.h"
#include "Session/SessionState.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace Client::FrontEnd::In
{
namespace
{
// 0x4c20a0 construye en orden sobre pool[slot]: la última entrada reemplaza la anterior.
// La vista UI es única por slot; el evento conserva aparte todas las construcciones recibidas.
void KeepLastCharacterPerSlot(Protocol::FrontEnd::CharacterList& list)
{
    std::vector<Protocol::FrontEnd::CharacterEntry> unique;
    unique.reserve(list.characters.size());
    for (auto entry = list.characters.rbegin(); entry != list.characters.rend(); ++entry)
    {
        if (std::ranges::find(unique, entry->slot, &Protocol::FrontEnd::CharacterEntry::slot) == unique.end())
        {
            unique.push_back(*entry);
        }
    }
    std::ranges::reverse(unique);
    list.characters = std::move(unique);
}
} // namespace

// La lista se guarda en el orden en que llega, aunque venga vacía: el original pasa igual al estado
// 0x33 (0x4c20a0). Elegir es del jugador.
void OnCharacterList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != Session::SessionState::WaitingCharacterList)
    {
        session.Log().Warning("se ignora la lista de personajes (F3 00): {}", OutOfTurn);
        return;
    }
    auto list = Protocol::FrontEnd::ReadCharacterList(packet);
    if (!list.HasValue())
    {
        session.Log().Warning("se ignora la lista de personajes (F3 00): {}", Unreadable);
        return;
    }
    auto received = std::move(list).Value();
    Protocol::FrontEnd::CharacterList view = received;
    KeepLastCharacterPerSlot(view);
    flow.characters = std::move(view);
    flow.chosenSlot.reset();
    if (!session.ApplyCharacter(CharacterListReceived{std::move(received)}))
    {
        return;
    }
    session.Log().Info("la lista trae {} personajes: se espera la elección", flow.characters->characters.size());
    session.SetState(Session::SessionState::ChoosingCharacter);
}

// 0x4c2290: con 1, el nuevo va a su lugar con su nombre, su nivel y su clase, sin equipo (0x517270,
// Q-C103), y pisa al que estuviera ahí; con 0 o 2, un aviso que vuelve a abrir la ventana. Con otro,
// el original no hace nada y se queda esperando con el aviso 0x5d abierto (Q-C114): acá, también, y
// el tope de la espera cierra la sesión. Un lugar de más de 4 no tiene posición en el original
// (0x4c2290 deja la de la pila): no se suma.
void OnCreateResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != Session::SessionState::WaitingCreateResult)
    {
        session.Log().Warning("se ignora la respuesta de crear un personaje (F3 01): {}", OutOfTurn);
        return;
    }
    auto read = Protocol::FrontEnd::ReadCharacterCreateResult(packet);
    if (!read.HasValue())
    {
        session.Log().Warning("se ignora la respuesta de crear un personaje (F3 01): {}", Unreadable);
        return;
    }
    const Protocol::FrontEnd::CharacterCreateResult& created = read.Value();
    if (created.result != Protocol::FrontEnd::CharacterCreated && created.result != Protocol::FrontEnd::CreateRefused &&
        created.result != Protocol::FrontEnd::CreateRefusedOther)
    {
        session.Log().Warning(
            "se ignora la respuesta de crear un personaje (F3 01): el resultado {} no lo atiende el original",
            created.result);
        return;
    }
    flow.createResult = created.result;
    if (created.result == Protocol::FrontEnd::CharacterCreated)
    {
        if (created.slot > Protocol::FrontEnd::MaxCharacterSlot || !flow.characters)
        {
            session.Log().Warning("el personaje creado no se suma: el lugar {} no está en la selección", created.slot);
        }
        else
        {
            Protocol::FrontEnd::CharacterEntry entry;
            entry.slot = created.slot;
            entry.name = created.name;
            entry.level = created.level;
            entry.classByte = created.classByte;
            entry.withoutEquipment = true;
            entry.guildStatus = Protocol::FrontEnd::NoGuildStatus;
            std::vector<Protocol::FrontEnd::CharacterEntry>& characters = flow.characters->characters;
            const auto same = std::ranges::find(characters, entry.slot, &Protocol::FrontEnd::CharacterEntry::slot);
            if (same != characters.end())
            {
                *same = entry;
            }
            else
            {
                characters.push_back(entry);
            }
            if (!session.ApplyCharacter(CharacterCreated{entry}))
            {
                return;
            }
            session.Log().Info("se creó el personaje del lugar {}", entry.slot);
        }
    }
    else
    {
        session.Log().Info("el GameServer no creó el personaje: {}", created.result);
    }
    session.SetState(Session::SessionState::ChoosingCharacter);
}

// 0x4e2b10 lee la respuesta en línea y solo abre su aviso; el 0x60 (con 1) borra al elegido cuando
// llega (Q-C104). Acá se saca al que se mandó, y queda sin elegido.
void OnDeleteResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != Session::SessionState::WaitingDeleteResult)
    {
        session.Log().Warning("se ignora la respuesta de borrar un personaje (F3 02): {}", OutOfTurn);
        return;
    }
    auto read = Protocol::FrontEnd::ReadCharacterDeleteResult(packet);
    if (!read.HasValue())
    {
        session.Log().Warning("se ignora la respuesta de borrar un personaje (F3 02): {}", Unreadable);
        return;
    }
    flow.deleteResult = read.Value();
    if (*flow.deleteResult == Protocol::FrontEnd::CharacterDeleted && flow.characters && flow.deletingSlot)
    {
        std::erase_if(flow.characters->characters, [&flow](const Protocol::FrontEnd::CharacterEntry& entry)
                      { return entry.slot == *flow.deletingSlot; });
        if (!session.ApplyCharacter(CharacterDeleted{*flow.deletingSlot}))
        {
            return;
        }
        flow.chosenSlot.reset();
        session.Log().Info("se borró el personaje del lugar {}", *flow.deletingSlot);
    }
    else
    {
        session.Log().Info("el GameServer no borró el personaje: {}", *flow.deleteResult);
    }
    flow.deletingSlot.reset();
    session.SetState(Session::SessionState::ChoosingCharacter);
}

// 04 § La entrada al mundo: filtra los 23 campos wire y entrega al aplicador síncrono.
void OnWorldEntryReply(const Network::Packet& packet, LoginFlow&, ISessionLink& session)
{
    if (!packet.WasDecrypted())
    {
        // 0x4c396a: sin cifrar no entra al mundo y le avisa al GameServer con el F1 03 00 F3.
        session.Log().Warning(
            "la respuesta de entrada al mundo (F3 03) no llegó cifrada: se le avisa al GameServer (F1 03)");
        session.Send(Protocol::Session::WriteClearWorldEntryReport());
        return;
    }
    auto reply = Protocol::FrontEnd::ReadCharacterSelectResult(packet);
    if (!reply.HasValue())
    {
        session.Log().Warning("se ignora la respuesta de entrada al mundo (F3 03): {}", Unreadable);
        return;
    }
    // El sink publica el 0x3d desde acá (PublishWorldEntry); un error después de publicarlo
    // igual termina en ApplicationFailed.
    static_cast<void>(session.ApplyWorldEntry(std::move(reply).Value()));
}

// 04 § El F3 10, el inventario: conserva el wire y entrega incluso la lista vacía al aplicador.
void OnInventoryReply(const Network::Packet& packet, LoginFlow&, ISessionLink& session)
{
    if (!packet.WasDecrypted())
    {
        // 0x4c55a0 vacía el inventario antes de mirar el flag, y sin cifrar le avisa al GameServer con el
        // mismo F1 03 00 F3 que el F3 03 (0x4c56ed..0x4c5e3c), sin leer el paquete.
        session.Log().Warning("el inventario (F3 10) no llegó cifrado: se vacía y se le avisa al GameServer (F1 03)");
        if (!session.Apply(WorldStep::ClearInventory))
        {
            return;
        }
        session.Send(Protocol::Session::WriteClearWorldEntryReport());
        return;
    }
    auto reply = Protocol::Items::ReadInventoryList(packet);
    if (!reply.HasValue())
    {
        session.Log().Warning("se ignora el inventario (F3 10): {}", Unreadable);
        return;
    }
    static_cast<void>(session.ApplyInventory(std::move(reply).Value()));
}
} // namespace Client::FrontEnd::In
