#pragma once

#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"

// The pet trainer's windows drawn from their views as 0x44b510 drew them, until their documents do (shop Task 16
// deletes this).
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::PetTrainer
{
// The menu or the recovery, with their buttons and close button where `layout` has them and the view's texts in
// TrainerViews.h's fonts and colors. Writes nothing of the game.
void DrawTheTrainerSmallView(Ui::GameHudContext& context, const TrainerSmallView& view,
                             const Kernel::TrainerLayout& layout);

// The box, the same.
void DrawTheTrainerBoxView(Ui::GameHudContext& context, const TrainerBoxView& view,
                           const Kernel::TrainerLayout& layout);
} // namespace Client::PetTrainer
