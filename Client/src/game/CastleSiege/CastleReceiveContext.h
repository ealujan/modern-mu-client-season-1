#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Protocol/Outgoing.h"
#include "Render/ReferenceScreen.h"

#include <functional>
#include <filesystem>
#include <cstdint>
#include <string>

namespace Client::Core
{
class Log;
} // namespace Client::Core

namespace Client::Tables
{
class TextTable;
} // namespace Client::Tables

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Render::Text
{
class ITextMeasure;
} // namespace Client::Render::Text

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Ui
{
enum class PanelDialogOwner : std::uint8_t;
} // namespace Client::Ui

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Terrain
{
struct WorldTerrain;
} // namespace Client::Terrain

namespace Client::CastleSiege
{
struct CastleSiegeState;

// The castle's own state and the chat its messages go to.
struct CastleStates
{
    CastleSiegeState& castle;
    Chat::ChatRuntime& chat;
};

// The GameServer: the C1 that B2 02 with 1 sends (0x4df1a0).
using CastleSender = std::function<void(Protocol::Outgoing)>;

// What answers the panel dialog by its owner (Guild::AnswerThePanelDialog, which hands the castle's owners back to
// AnswerTheCastleWindowDialog): the castle's cancels (0x660340) call it, and the guild lends it.
using PanelDialogAnswerer = Core::Expected<bool, std::string> (*)(Kernel::WorldState& world, const CastleSender& send,
                                                                  Ui::PanelDialogOwner owner, std::uint32_t reason);

struct CastleReceiveContext
{
    Kernel::WorldState& world;
    CastleSiegeState& castle;
    Chat::ChatRuntime& chat;
    // The CRT's rand(): what B2 00 opens (0x6599a0) goes through the panel registry.
    Crt::CrtRandom& random;
    // What is discarded (a record that would fall outside 0x7d5c504..0x7d5c658, Q-C1360) goes to the log.
    Core::Log& log;
    // What measures the messages (0x555190); without a measurer, whatever shows one stops with an error.
    const Render::Text::ITextMeasure* measure = nullptr;
    Core::PixelSize screen = Render::ReferenceScreen;
    // Text.bmd: 860, 1386, 1500..1527, 1609 and 1616.
    const Tables::TextTable* texts = nullptr;
    CastleSender send{};
    // Without it, a cancel of a dialog with an owner stops (0x6603c0).
    PanelDialogAnswerer answerThePanelDialog = nullptr;
    std::filesystem::path dataRoot{};
    std::uint32_t tick = 0;
    const Kernel::WorldEntryResources* entryResources = nullptr;
    // The current map's terrain, whose .att and light the siege's B2 reloads (0x4294c0); without it, that stops.
    Terrain::WorldTerrain* terrain = nullptr;
    // The models a creation loads (Assets::AssetsState::fauna), whose texture table takes the B9 02's castle flag;
    // without them, that stops.
    Assets::FaunaModels* faunaModels = nullptr;
};
} // namespace Client::CastleSiege
