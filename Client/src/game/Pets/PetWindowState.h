#pragma once

#include <cstdint>

namespace Client::Pets
{
struct PetWindowState
{
    // 0x723910: the pet window's tab (0 the horse, which 0x424e40 draws, and 1 the raven, 0x416670), which 0x424759's
    // two buttons choose. The 0x723911 next to it is Ui::DelegatedPanels::pet.
    std::uint8_t tab = 0;
};
} // namespace Client::Pets
