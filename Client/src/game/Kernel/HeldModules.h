#pragma once

#include "GameApi.h"

#include <memory>

namespace Client::Effects
{
class ModelEffects;
} // namespace Client::Effects

namespace Client::Hud
{
struct MapBanner;
} // namespace Client::Hud

namespace Client::Tooltips
{
struct ItemHelpLevels;
struct TooltipLines;
} // namespace Client::Tooltips

namespace Client::Ui
{
struct ChatLogFrame;
struct MessageFrameState;
struct SlideBanner;
} // namespace Client::Ui

namespace Client::Session
{
struct HudStates;
struct MapStates;
} // namespace Client::Session

// The modules' states that HudState and WorldMap hold (ADR 0029, Decision 2): Session defines and builds them
// (Session/HeldModules.cpp), so Kernel includes none of their headers, and each field is a reference into its holder's
// own states. A copy copies the states and a move moves them, each into the holder's own, so a field never names
// another holder's.
namespace Client::Kernel
{
struct QuickSlots;

class GAME_API HudModules
{
public:
    HudModules();
    HudModules(const HudModules& other);
    HudModules(HudModules&& other);
    HudModules& operator=(const HudModules& other);
    HudModules& operator=(HudModules&& other);
    ~HudModules();

private:
    explicit HudModules(std::unique_ptr<Session::HudStates> states);

    std::unique_ptr<Session::HudStates> m_states;

public:
    QuickSlots& quickSlots;
    // What the chat's drawings write (milestone 3): the log's frame (the step sets its corner), the widths and the
    // blinks of the old area and the notices.
    Ui::ChatLogFrame& chatFrame;
    Ui::MessageFrameState& messageFrame;
    // [0x5763528]: Slide.bmd's banner (0x46aea0), which the 15 draws (0x46b090) and writes while drawing (the opacity,
    // the shift, the scrolling text and 0x5762ee4). The 0x3eb timer and the 0D fill it, and the UI step advances it.
    Ui::SlideBanner& slides;
    // [0x5763534]: the banner with the map's name (Scenes/MapBanner.h), which the 19 draws (0x65dd70).
    Hud::MapBanner& mapBanner;
    // 0x78793c8, 0x787a560 and 0x78a9230: the tooltips' lines, their colors and their bold flags (CL8 milestone 5).
    Tooltips::TooltipLines& tooltip;
    // 0x787a15c and 0x6c9334: the item help's per-level table and its item (−1 in the .data), which 0x5afc00 fills.
    Tooltips::ItemHelpLevels& itemHelp;
};

// WorldMap is neither copied nor moved: one per world, like its globals.
class GAME_API MapModules
{
public:
    MapModules();
    MapModules(const MapModules&) = delete;
    MapModules(MapModules&&) = delete;
    MapModules& operator=(const MapModules&) = delete;
    MapModules& operator=(MapModules&&) = delete;
    ~MapModules();

private:
    explicit MapModules(std::unique_ptr<Session::MapStates> states);

    std::unique_ptr<Session::MapStates> m_states;

public:
    // The effects with a model (0x7491fd8), the arrival effect's (0x61f) included.
    Effects::ModelEffects& effects;
};
} // namespace Client::Kernel
