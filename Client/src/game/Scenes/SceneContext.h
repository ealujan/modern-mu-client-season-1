#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"
#include "Input/InputState.h"
#include "Render/ITextureStore.h"
#include "Models/Cloth.h"
#include "Render/Text/IGlyphRasterizer.h"

#include <filesystem>
#include <string>

namespace Client::Camera
{
struct GameCamera;
struct GameCameraInput;
} // namespace Client::Camera

namespace Client::Platform
{
class IClipboard;
} // namespace Client::Platform

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Session
{
struct ModuleStates;
} // namespace Client::Session

namespace Client::FrontEnd
{
class SelectionState;
} // namespace Client::FrontEnd

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Gui
{
class GuiHost;
} // namespace Client::Gui

namespace Client::GameGui
{
class IClientSettings;
} // namespace Client::GameGui

// What the scenes share. main.cpp builds it and it outlives the SceneManager; the tests, with a FakeTextureStore
// (support/). What was read before the first scene goes apart, in GameData.h.
namespace Client::Scenes
{
class StageProfile;

// Where they read from (the client's Data\), where they upload their textures (Render::ITextureStore), the log and
// the loop's clock.
struct SceneContext
{
    std::filesystem::path dataRoot;
    Render::ITextureStore& textures;
    Core::Log& log;
    // SceneManager's: what the original reads from DAT_05767b88 in the logic, like the login character's action
    // (0x634c60). nullptr without a loop (the tests that do not look at it): the scene acts as if there were none.
    Core::IClock* clock = nullptr;
    // The cloth's globals (Models/Cloth.h): the base wind, the logic step counter and the CRT's rand(), which scenes 2,
    // 4 and 5 advance on each step (0x637700). nullptr without a loop: the characters go without cloth.
    Models::ClothWorld* cloth = nullptr;
    // The loop's keyboard and mouse, those of each step: what the original reads in the draw from the WndProc's
    // globals, like the cursor (0x5ac2d0, Ui/GameCursor.h). nullptr without a loop: no cursor.
    const Input::InputState* input = nullptr;
    // 0x635ae0's global state: it lives in main and survives the scene changes.
    Camera::GameCamera* camera = nullptr;
    // 0x635ae0's inputs, not a full copy of the Hero actor. SelectionState publishes the position each reception
    // builds; the selection draw writes Hero Z = 163 after the camera. L1 will bring the reply's XYZ for the game.
    Camera::GameCameraInput* cameraInput = nullptr;
    // The selection on the durable pool's first five records (WorldState) and the current world tables. main owns both
    // and they outlive all the scenes; it keeps the login's tables after its Leave.
    FrontEnd::SelectionState* selection = nullptr;
    // What WinMain zeroes and lasts until closing (WorldState.h): the own record and the globals of the world entry
    // wait (WorldState::States). It is the same one `selection` lends. nullptr in the tests that do not look at it: the
    // selection enters without preparing the own record, and the world loading and the game do not enter (their Enter
    // gives the error), because the wait lives there.
    Kernel::WorldState* world = nullptr;
    // The GetTextExtentPointA of the texts' DC (0x57634f4) outside the draw: the mouse over the chat record's names
    // (0x45dec0) and the messages' cuts. nullptr without a loop: it does not measure.
    const Render::Text::ITextMeasure* textMeasure = nullptr;
    // Those of the world replies (the session's world), which main builds once: the game uses them to pick up, drop and
    // equip (InventoryServicesOf). nullptr in the tests that do not look at it: what needs to dress the hero, the raven
    // or the messages stops.
    const Kernel::WorldEntryResources* worldEntry = nullptr;
    // The main thread's clipboard for the EDITs; nullptr in tests that do not edit text.
    Platform::IClipboard* clipboard = nullptr;
    // What each module owns of the original's globals, beside `world` (ADR 0029). nullptr in the tests that do not
    // look at it: the selection and the game do not enter, as without `world`.
    Session::ModuleStates* states = nullptr;
    // 0x57630a0: the saved account WinMain's options reader leaves (the registry's ID, 0x4b928c) and the login's build
    // writes in its EDIT (0x6415c0), in the bytes of the code page. MuRet's comes from the config. Empty: none.
    std::string savedAccount{};
    // --auto-enter: the selection enters with its first character once it has the list, without clicks.
    bool autoEnter = false;
    // --stats: where the stages of the scenes' tables add their time (FrameScript.h). nullptr: not timed.
    StageProfile* stageProfile = nullptr;
    // The interface's host (ADR 0036), where the scenes open the skins' windows; main updates it each frame. nullptr in
    // the tests that do not look at it: no window opens.
    Gui::GuiHost* gui = nullptr;
    // The client's settings the options panel shows and saves (app/'s, over the config file). nullptr in the tests that
    // do not look at them: the panel offers only the screen's size and saves nothing.
    GameGui::IClientSettings* settings = nullptr;
};
} // namespace Client::Scenes
