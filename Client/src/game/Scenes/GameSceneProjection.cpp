#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "WorldObjects/WorldObjectsState.h"

#include "Actors/ActorPickingBox.h"
#include "Scenes/GameSceneFrameProjection.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/ActorState.h"
#include "Terrain/DynamicWorldLight.h"
#include "Kernel/ActorState.h"
#include "Models/LogicalAccess.h"
#include "Models/Cloth.h"
#include "Ui/GameUiState.h"
#include "Kernel/KalimaWater.h"
#include <memory>
#include <span>
#include <cstdint>

namespace Client::Scenes
{
void PrepareDrawProjection(GameFrame& frame, int frames)
{
    frame.projectingFrame = frames == 0;
    if (!frame.projectingFrame)
        return;
    if (!frame.projection)
        frame.projection = std::make_unique<GameSceneFrameProjection>();
    auto& world = *frame.context.world;
    frame.projection->tail = world.DrawTail();
    // The joints of the UI's local object (0x1a18) die before the original's next draw (Q-C1821).
    Items::HideUiItemJoints(frame.projection->tail);
    frame.projection->lighting = DynamicLight(frame).Lighting();
    frame.projection->modelState = world.Runtime().worldObjects.modelState;
    frame.projection->items = world.Runtime().itemRender;
    frame.projection->cloth = *frame.context.cloth;
    frame.projection->effects = world.Map().effects;
    frame.projection->particles = world.Particles();
    frame.projection->objects = world.Map().objects;
    frame.projection->actorPickingBoxes.clear();
    frame.projection->actorPickingBoxes.reserve(world.Actors().size());
    for (const Kernel::ActorState& actor : world.Actors())
        frame.projection->actorPickingBoxes.push_back(Actors::PickingBoxOf(actor));
    frame.projection->kalima = world.Map().kalima ? world.Map().kalima->CloneForFrame() : nullptr;
    const auto& hero = world.Hero();
    frame.projection->heroXDepth = hero.cellXAccesses;
    frame.projection->heroYDepth = hero.cellYAccesses;
    frame.projection->ownRecordDepth = world.OwnRecordDepth();
    frame.projection->cameraShake = CameraInputState(frame).shake;
    frame.projection->hud = world.Hud();
    frame.projection->crywolfSandOverlay = world.Crywolf().sandOverlay;
    frame.projection->crywolfInterface = world.Crywolf().ui;
    frame.projection->sound.reset();
    frame.projection->altLatch = world.GameUi().keyLatches[Ui::AltVirtualKey];
    frame.projection->altNames = world.GameUi().altNames;
    frame.projection->oldWindows = world.OldWindows();
}
Kernel::GameDrawTailState& FrameTail(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->tail : frame.context.world->DrawTail();
}
Terrain::TerrainLighting& FrameLighting(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->lighting : DynamicLight(frame).Lighting();
}
Models::ClothWorld& FrameCloth(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->cloth : *frame.context.cloth;
}
Kernel::ObjectModelStepState& FrameModelState(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->modelState
                                 : frame.context.world->Runtime().worldObjects.modelState;
}
Actors::Drawing::GameItemRenderState& FrameItemRender(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->items : frame.context.world->Runtime().itemRender;
}
Effects::ModelEffects& FrameEffects(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->effects : frame.context.world->Map().effects;
}
Particles::Particles& FrameParticles(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->particles : frame.context.world->Particles();
}
std::span<Kernel::WorldObject> FrameObjects(GameFrame& frame)
{
    return frame.projectingFrame ? std::span(frame.projection->objects) : std::span(frame.context.world->Map().objects);
}
Kernel::KalimaWater* FrameKalima(GameFrame& frame)
{
    return frame.projectingFrame ? frame.projection->kalima.get() : frame.context.world->Map().kalima.get();
}
std::uint8_t ReadFrameHeroCell(GameFrame& frame, bool x)
{
    auto& hero = frame.context.world->Hero();
    auto& depth = frame.projectingFrame ? (x ? frame.projection->heroXDepth : frame.projection->heroYDepth)
                                        : (x ? hero.cellXAccesses : hero.cellYAccesses);
    const Models::LogicalAccess access(depth, FrameCloth(frame).random, Models::SmallLogicalCloseRandoms);
    return x ? hero.cellX : hero.cellY;
}
} // namespace Client::Scenes
