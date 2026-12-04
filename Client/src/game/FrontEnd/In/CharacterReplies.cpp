#include "FrontEnd/In/CharacterReplies.h"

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
#include "FrontEnd/SessionState.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace Client::FrontEnd::In
{
namespace
{
// 0x4c20a0 builds pool[slot] in order: the last entry replaces the previous one. The UI view is one per slot; the event
// keeps every construction received.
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

// The list is kept in arrival order, even empty: the original moves to state 0x33 all the same (0x4c20a0). Choosing is
// the player's.
void OnCharacterList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingCharacterList)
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
    if (!session.ApplyCharacterList(std::move(received)))
    {
        return;
    }
    session.Log().Info("la lista trae {} personajes: se espera la elección", flow.characters->characters.size());
    session.SetState(FrontEnd::SessionState::ChoosingCharacter);
}

// 0x4c2290: with 1, the new one takes its slot with its name, level and class, unequipped (0x517270, Q-C103), over
// whoever was there; with 0 or 2, a warning that reopens the window. With another value the original does nothing and
// waits with warning 0x5d open (Q-C114): so does MuRet, and the wait's limit closes the session. A slot over 4 has no
// position in the original (0x4c2290 leaves the stack's): it is not added.
namespace
{
// False when the session does not take it: the state stays.
bool AddTheCreatedCharacter(const Protocol::FrontEnd::CharacterCreateResult& created, LoginFlow& flow,
                            ISessionLink& session)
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
    if (!session.ApplyCreatedCharacter(entry))
    {
        return false;
    }
    session.Log().Info("se creó el personaje del lugar {}", entry.slot);
    return true;
}
} // namespace

void OnCreateResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingCreateResult)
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
        else if (!AddTheCreatedCharacter(created, flow, session))
        {
            return;
        }
    }
    else
    {
        session.Log().Info("el GameServer no creó el personaje: {}", created.result);
    }
    session.SetState(FrontEnd::SessionState::ChoosingCharacter);
}

// 0x4e2b10 reads the reply inline and only opens its warning; the 0x60 (with 1) deletes the chosen one on arrival
// (Q-C104). MuRet removes the one it sent, and nobody stays chosen.
void OnDeleteResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingDeleteResult)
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
        if (!session.ApplyDeletedCharacter(*flow.deletingSlot))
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
    session.SetState(FrontEnd::SessionState::ChoosingCharacter);
}

// 04 § La entrada al mundo: filters the 23 wire fields and hands them to the synchronous applier.
void OnWorldEntryReply(const Network::Packet& packet, LoginFlow&, ISessionLink& session)
{
    if (!packet.WasDecrypted())
    {
        // 0x4c396a: in clear it does not enter the world and tells the GameServer with F1 03 00 F3.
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
    // The application publishes the 0x3d from here (PublishWorldEntry); an error after publishing it still ends in
    // ApplicationFailed.
    static_cast<void>(session.ApplyWorldEntry(std::move(reply).Value()));
}

// 04 § «El F3 10, el inventario»: keeps the wire and hands even an empty list to the applier.
void OnInventoryReply(const Network::Packet& packet, LoginFlow&, ISessionLink& session)
{
    if (!packet.WasDecrypted())
    {
        // 0x4c55a0 empties the inventory before looking at the flag, and in clear tells the GameServer with the F3
        // 03's F1 03 00 F3 (0x4c56ed..0x4c5e3c), without reading the packet.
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
