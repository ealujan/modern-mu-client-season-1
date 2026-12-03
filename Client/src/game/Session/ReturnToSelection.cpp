#include "Session/ReturnToSelection.h"

#include "Core/Expected.h"
#include "Items/ItemsState.h"

#include "Assets/FaunaModels.h"
#include "Maps/MapId.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Events/Crywolf/CameraTour.h"
#include "Events/Crywolf/In/CrywolfPackets.h"
#include "Events/EventMapObject.h"
#include "Events/EventsState.h"
#include "Kernel/DrawTailState.h"
#include "Guild/GuildState.h"
#include "Guild/GuildWindow.h"
#include "Items/InventoryMoves.h"
#include "Session/MapLoad.h"
#include "Kernel/OwnCharacterRecord.h"
#include "PersonalShop/PersonalShopLists.h"
#include "Pets/PetStats.h"
#include "PetTrainer/PetTrainer.h"
#include "Npc/NpcWindows.h"
#include "Protocol/Outgoing.h"
#include "Ui/PanelDialog.h"
#include "Quests/Quests.h"
#include "Kernel/SceneId.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Music/MapMusic.h"
#include "Chat/WhisperSenders.h"
#include "Camera/GameCamera.h"
#include "Audio/SoundId.h"
#include "Chat/ChatRuntime.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/DuelState.h"
#include "Kernel/PartyMembers.h"
#include "Session/SessionGlobals.h"
#include "Movement/GameMovementState.h"
#include "Ui/GameUiState.h"

#include <cstdint>
#include <string>

namespace Client::Session
{
namespace
{
// 0x61ef04: 0x510f70 con −1, que solo deja vivo a uno con la clave 0xffff (Q-C212).
constexpr std::int32_t NoKey = -1;
// 0x4c24b3 y 0x4c2540: el mundo en curso en −1.
constexpr Maps::MapId NoMap = Maps::NoMap;

// 0x61eef0: objetos, pools, ítems del piso y personajes; conserva terreno y héroe publicado.
Core::Expected<void, std::string> ReleaseTheGame(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    ReleaseTheMapObjects(world.Map());
    Assets::FaunaModels* models = Kernel::FaunaModelsOf(resources);
    // 0x61eef5 and 0x61eefa.
    if (models != nullptr)
        models->ReleaseTheCreatureModels();
    if (world.AudioPlayback() != nullptr)
    {
        world.AudioPlayback()->ReleaseWorldSounds();
        if (models == nullptr)
            return Core::Unexpected(std::string("0x61eef0: no fauna models (0x5769ad8)"));
        models->ResetSoundRegistrationStamps();
    }
    ClearWorldTransientPools(world);
    for (auto& item : world.DrawTail().floorItems)
        item.alive = false;
    KillOtherActors(world, NoKey);
    return {};
}

// 0x42fdc0. Con 2 precede a 0x61eef0; con 1 va después.
void ResetTheInterface(Kernel::WorldState& world)
{
    // Los globales de la interfaz de Crywolf a su valor inicial, el estado (0x42fe32), la etapa (0x723c05) y
    // 0x723c08 en 0 y el NPC elegido de la llegada (0x6c8e54, 0x42fdf8) en −1 (CL9 hito 11).
    Events::Crywolf::In::ResetTheCrywolfInterface(world);
}

// 0x4c2480: los callbacks de red observan el estado en sus dos sitios nativos.
Core::Expected<void, std::string> ResetAfterLogout(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Session::RuntimeStates& runtime = world.States();
    CastleSiege::ResetSiegeClock(runtime.castleSiege); // 0x4c2480..0x4c249c: conserva hora, minuto y tick.
    world.GuildBattle().soccer.active = false;         // 0x4c24e1.
    // 0x4c24a1..0x4c24fb: the F3 24 result; 0x4c2501, the F3 22's time; 0x4c24d5, the summon's life.
    world.GuildBattle().guildWarOutcome = {};
    world.GuildBattle().timeValue = 0;
    world.Hud().summonLife = 0;
    world.GameUi().field5767954 = 0;
    runtime.items.floor.pendingPickUp = -1;
    resources.camera.level = 0;
    world.SelectedTargets().fill(-1);
    world.GameUi().autoAttack = true;
    world.GameUi().hoveredItem = {}; // 0x4c253a
    world.CurrentMap() = NoMap;
    // 0x4c2546→0x419900: primero cierra el byte de la misión; el resto del reset todavía no corrió.
    world.Panels().delegated.quest = 0;
    if (resources.sendWindowClose)
        resources.sendWindowClose();
    // 0x4c254b: el personaje que se sigue (0x6c8e50) en −1.
    runtime.movement.followTarget = -1;
    // 0x4c2557..0x4c2581: the repair, 0x6c8e4d, the HUD's skill tooltip, the six notices (0x5545f0, without their
    // count) and the help's overlay.
    world.Panels().repairMode = 0;
    runtime.items.field78abb10 = 0;
    runtime.session.byte6c8e4d = 0xff;
    world.GameUi().skillTooltip = -1;
    runtime.chat.area.notices = {};
    world.Panels().overlayMode = 0;
    {
        // 0x4c2575..0x4c264b: cierre independiente de 3.848 rand() cuando no quedan accesos.
        const Models::LogicalAccess access(world.OwnRecordDepth(), resources.cloth.random,
                                           Models::OwnRecordCloseRandoms);
        Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        own.speedAdjustBits = 0;
        own.word3e = 0;
        own.word40 = 0;
        own.word42 = 0;
    }
    // 0x4c2650..0x4c2664: the chips' count and Muto's three numbers.
    world.Panels().field78abb04 = 0;
    runtime.events.mutoNumbers.fill(0xffff);
    runtime.chat.noticeSound = false;
    Chat::ClearTheWhisperSenders(runtime.chat.whisperSenders);
    // 0x4c2676..0x4c2680: with the event object, 0x40ba20.
    if (runtime.events.eventObject)
        Events::ResetThePlayState(*runtime.events.eventObject);
    // 0x4c2685 → 0x5e3c70: the party's count and the invitation's key.
    world.Hud().partyCount = 0;
    world.Party().requestKey = 0;
    Quests::ResetTheQuests(runtime.quest, world.Panels().delegated.quest);
    // 0x4c26d5 → 0x5ecda0: the duel's request, the duel and its two scores.
    world.GameUi().field78abad9 = 0;
    world.Duel().active = 0;
    world.Duel().ownScore = 0;
    world.Duel().rivalScore = 0;
    // 0x657670: reset silencioso de660090, sin callback ni cleanup del EDIT.
    Ui::ResetThePanelDialog(world.Panels().delegated.panelDialog);
    Guild::ClearTheGuildNotice(runtime.guild.window);
    const Items::InventoryServices services = Items::InventoryServicesOf(resources);
    // 0x4499b0 sólo manda el segundo31 si la caja está vacía. Con socket cerrado se intenta sin salida.
    const Npc::NpcWindowSender send = [&resources](Protocol::Outgoing) -> Core::Expected<void, std::string>
    {
        if (resources.sendWindowClose)
            resources.sendWindowClose();
        return {};
    };
    const auto trainer = PetTrainer::CloseTheTrainer(world, &services, send);
    if (!trainer.HasValue())
        return Core::Unexpected(trainer.Error());
    // Un false por caja ocupada conserva al entrenador, pero NO impide la cola.
    Pets::ResetThePets(runtime.petWindow, world.Panels().delegated.pet, world.PetStats());
    PersonalShop::ResetThePersonalShops(world.PersonalShop());
    // 0x4c26ec..0x4c26fd: el recorrido de la cámara, 0x403300 y después 0x403d60 (que con +0x14c recién en 10000 no
    // borra a nadie).
    Events::Crywolf::ResetTheCameraTour(world.CameraTour());
    // MuRet: la cámara copia la posición del héroe publicado, que la selección lee desde acá (Q-C213).
    resources.cameraInput.hero = world.Hero().position;
    return {};
}

Core::Expected<void, std::string> RestoreTheCursor(const Kernel::WorldEntryResources& resources)
{
    const Items::InventoryServices services = Items::InventoryServicesOf(resources);
    return Items::ReturnTheCursorItem({.world = resources.world,
                                       .items = resources.world.States().items,
                                       .random = resources.cloth.random,
                                       .services = services});
}

void StopAudioForSceneReturn(Kernel::WorldState& world)
{
    if (world.AudioPlayback() == nullptr)
        return;
    Music::StopTheWorldMusic(world.Music());
    for (std::int32_t sound = 0; sound < 0x27e; ++sound)
        world.StopSound(Audio::SoundId{sound}, true);
}
} // namespace

Core::Expected<void, std::string> PrepareReturnToSelection(const Kernel::WorldEntryResources& resources)
{
    // 0x4c3626..0x4c363a: sonidos, cursor vacío, 0x61eef0 y 0x42fdc0.
    StopAudioForSceneReturn(resources.world);
    if (auto restored = RestoreTheCursor(resources); !restored.HasValue())
        return restored;
    if (auto released = ReleaseTheGame(resources); !released.HasValue())
        return released;
    ResetTheInterface(resources.world);
    resources.world.OrderedScene() = Kernel::SceneId::CharacterSelect; // 0x4c363f
    return {};
}

Core::Expected<void, std::string> CompleteReturnToSelection(const Kernel::WorldEntryResources& resources)
{
    // 0x4c38eb y0x4c38f9: después delF3 00, antes de4c2480.
    resources.selection.BeginSelection();
    resources.world.DrawingEnabled() = false;
    return ResetAfterLogout(resources);
}

Core::Expected<void, std::string> ApplyReturnToSelection(const Kernel::WorldEntryResources& resources)
{
    auto prepared = PrepareReturnToSelection(resources);
    if (!prepared.HasValue())
        return prepared;
    return CompleteReturnToSelection(resources);
}

Core::Expected<void, std::string> PrepareReturnToServerList(const Kernel::WorldEntryResources& resources)
{
    // 0x4c275c..0x4c2779: sólo en escena 5, pero ANTES de comprobar el cifrado.
    if (!resources.scene || resources.scene() != Kernel::SceneId::Game)
        return {};
    ResetTheInterface(resources.world);
    StopAudioForSceneReturn(resources.world);
    if (auto restored = RestoreTheCursor(resources); !restored.HasValue())
        return restored;
    return ReleaseTheGame(resources);
}

Core::Expected<void, std::string> ApplyReturnToServerList(const Kernel::WorldEntryResources& resources)
{
    // 0x4c2f0f -> 0x61cc50: también desde selección. No llama 0x607b40 (ítems del piso).
    ReleaseTheFrontEndWorld(resources.world);
    // 0x4c2ef3..0x4c2f51: el socket ya está cerrado. Leave/Enter liberan los recursos de escena
    // (0x61cc50) y reconstruyen el login, cuyas banderas de primera vez se reinician aquí.
    resources.world.OrderedScene() = Kernel::SceneId::Login;
    resources.selection.BeginSelection();
    resources.world.DrawingEnabled() = false;
    return ResetAfterLogout(resources);
}
Core::Expected<void, std::string> ResetForTheSelection(const Kernel::WorldEntryResources& resources)
{
    return ResetAfterLogout(resources);
}
} // namespace Client::Session
