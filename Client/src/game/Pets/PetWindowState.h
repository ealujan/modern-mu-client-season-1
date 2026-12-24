#pragma once

#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"

#include <cstdint>

namespace Client::Pets
{
struct PetWindowState
{
    // 0x723910: the pet window's tab (0 the horse, which 0x424e40 draws, and 1 the raven, 0x416670), which 0x424759's
    // two buttons choose. The 0x723911 next to it is Ui::DelegatedPanels::pet.
    std::uint8_t tab = 0;
    // The window's places: its turn writes them from its document, and the steps and its mouse tests read them.
    Kernel::PetLayout layout;
    // The window's and the raven label's documents, if the scene has them.
    PetPorts ports;
};
} // namespace Client::Pets
