#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/BarView.h"
#include "Hud/ExperienceNews.h"
#include "Hud/GaugeMotion.h"
#include "Hud/SkillMotion.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The bottom bar's season1 documents (interface step 4): barra-fondo.rml (stage 20), barra-medidores.rml (23 and 24),
// barra.rml (29 up to the friends' icons) and barra-frente.rml (29 after them), bound to one model "bar" that holds a
// Hud::BarView. The documents take no input: where the game compares the mouse with a rectangle of the bar, it asks
// their zones (InZone).
namespace Client::GameGui
{
inline constexpr std::string_view BarModelName = "bar";
// The bar's windows, one for each Hud::BarLayer in its order.
inline constexpr std::array<std::string_view, 4> BarDocuments{"barra-fondo", "barra-medidores", "barra",
                                                              "barra-frente"};
// The contract's word on the bar's fields, printed into contracts.md with its section.
inline constexpr std::string_view BarContractNotes =
    "- `chatLeft` and `chatRight` are where the chat's window starts and ends across, and `worldLeft` and "
    "`worldRight`\n"
    "  what the open windows leave of the world: the screen's left edge and the first window, or the screen's right\n"
    "  edge with none. In the bar's units: they follow the screen and the interface's size, and the chat's place, at\n"
    "  the left edge with two windows open. With the chat out of its window, the edges are where the window opens. "
    "The\n"
    "  game gives the four with the skills' list open, for a document that finds the list a place of its own.\n"
    "- `levelUp` is true for 3.2 seconds from the moment the hero goes up a level, and `experiencePartDone` is,\n"
    "  for 0.8 seconds, the part of the level that has just been completed, of 0 to 9; else -1. To enter the\n"
    "  world is neither, and a level more while `levelUp` is true does not start it again. They are there to\n"
    "  start an animation. `levelBefore` is, while `levelUp`, the level the hero had; else 0.\n"
    "- `experiencePercent`, of 0 to 100, is how much of the level is done: 100 only with the next level's\n"
    "  experience, or more. `experiencePhase` goes on past 10 then, as the original's. `experienceNow` and\n"
    "  `experienceNext` are the help's two numbers with their commas, and empty without the help.\n"
    "- `lifeValue` jumps from a value to the next; `lifeFill`, of 0 to 1, slides: down in 0.16 seconds, up in\n"
    "  0.35, and in 0.6 when the rise is a sixteenth of the maximum or more. `lifeShown` is the number that goes\n"
    "  with it. `lifeTrail` is `lifeFill` plus what was just lost, which stays 0.4 seconds and falls in 0.55.\n"
    "  `lifeRecovered` is true for 1.35 seconds from one of those big rises. On entering the world, after a map\n"
    "  loads and with another maximum the four are settled on the value. The mana's and the AG's do the same.\n"
    "- `skillBeforeArt` and the rest of `skillBefore...` are the skill that leaves the bar while the hero's new\n"
    "  one comes in; `skillBeforeArt` is empty at rest. `skillBelt` is how far that has gone, from 0 to 1 in 0.42\n"
    "  seconds, and goes up to 1.06 on the way; `skillSide` is 1 when the new one comes from the right, because it\n"
    "  is later in the list, and -1 from the left. `skillChangeSeconds` counts 1.25 seconds from its start, and is\n"
    "  -1 at rest. A skill chosen in the list starts 0.08 seconds later. To enter the world is no change.\n"
    "- `skillListOpen` is false from the moment the list closes, and nothing of it takes the mouse any more;\n"
    "  `skillListShown` stays true, with `skillList` and `ravenOrders`, until it has closed, 0.31 seconds at most.\n"
    "  `skillListRise` goes from 0 to 1 as it opens, in 0.16 seconds, and `skillListSpread` after it, from 0.07 to\n"
    "  0.36, past 1 on the way; both go back as it closes. `skillListChosen` is true when it closes because a\n"
    "  skill was chosen in it.\n"
    "- `item.left` and `item.top` are the corner of the document's own zone of that skill (`skillList` or\n"
    "  `ravenOrder`), in the bar's units: a document lays out the zones, where the cells end, and moves its cells\n"
    "  to them. `skillPointed` is the `item.slot` of the one under the mouse and, as the list closes, of the\n"
    "  chosen one; else -1. `skillMarkLeft` and\n"
    "  `skillMarkTop`, with `skillMarkShown`, are the corner of the one under the mouse, or of the hero's with\n"
    "  none, and slide from one to another in 0.1 seconds.\n"
    "- `chatFieldOpen` is given with the list open: the chat's field stands over the bar's top.\n"
    "- The tooltip of the hero's skill hangs from the zone `skillHelp`, for a document whose list opens over the\n"
    "  zone `skill`; without it, from `skill`. It takes no mouse.";

// A zone's box as whole units, truncated as the original's integers are, with the corner taken off its left and top
// (the corner 0, 0 for the zone's own place). The one rule every window that reads a zone as a layout box uses.
[[nodiscard]] GAME_API Kernel::LayoutBox WholeUnitsBox(const Gui::GuiBox& box, std::int32_t cornerX = 0,
                                                       std::int32_t cornerY = 0);

// The model "bar": each field of a Hud::BarView under its name, a member's member joined in camel case
// (life.help.shown is lifeHelpShown, skill.art is skillArt) and quickSlotCounts[i] as quickSlotCount<i>. Its floats
// reach quads and are exact (GuiModel::BindExact). skillList and ravenOrders are lists of records whose items carry a
// BarSkill's fields under their own names (item.art, item.cell...). levelUp, experiencePartDone, the gauges' fill,
// trail, shown and recovered (lifeFill, manaFill, agFill...) and what moves of the skills (skillBelt, skillListRise...)
// are the model's own: what it sees happen from a view to the next (Hud/ExperienceNews.h, Hud/GaugeMotion.h,
// Hud/SkillMotion.h). Its zones are the bar's places the game asks about
// (contracts.md).
class GAME_API BarModel
{
public:
    BarModel();
    // The model keeps pointers to its own variables.
    BarModel(const BarModel&) = delete;
    BarModel& operator=(const BarModel&) = delete;
    BarModel(BarModel&&) = delete;
    BarModel& operator=(BarModel&&) = delete;
    ~BarModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `view`, each that differs from what the documents show marked Changed. `places` are where
    // the documents have the skills of its open list (Frente).
    void Fill(Hud::BarLayer layer, const Hud::BarView& view, std::span<const Hud::SkillPlace> places = {});

private:
    Gui::GuiModel m_model{std::string(BarModelName)};
    // What the documents show.
    Hud::BarView m_shown;
    // What they have seen since the bar opened, which is when the hero enters the world.
    Hud::ExperienceWatch m_experience;
    Hud::GaugeWatch m_life;
    Hud::GaugeWatch m_mana;
    Hud::GaugeWatch m_ag;
    Hud::SkillWatch m_skills;
    Hud::ExperienceNews m_shownNews;
    Hud::GaugeMotion m_shownLife;
    Hud::GaugeMotion m_shownMana;
    Hud::GaugeMotion m_shownAg;
    Hud::SkillMotion m_shownSkills;
    std::vector<Gui::GuiRecord> m_skillList;
    std::vector<Gui::GuiRecord> m_ravenOrders;
};

class GAME_API BarWindows
{
public:
    // The bar's four documents bound to one model "bar", of one skin (DocumentLayers::Open). `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<BarWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~BarWindows();
    BarWindows(const BarWindows&) = delete;
    BarWindows& operator=(const BarWindows&) = delete;
    BarWindows(BarWindows&&) = delete;
    BarWindows& operator=(BarWindows&&) = delete;

    // The layer's fields from `view` (Changed for what differs), the four windows laid out on `canvas` (Place) and the
    // layer's updated (GuiHost::Update(window)): its zones answer from now on. Where that moves the zones of the open
    // list of skills, once more, with its cells there.
    void Show(Hud::BarLayer layer, const Hud::BarView& view, const Render::CanvasTransform& canvas);
    // Each of the four not on `canvas` laid out there (GuiHost::Place), with what it last showed: their zones answer
    // there from now on.
    void Place(const Render::CanvasTransform& canvas);
    // The layer's window, as last shown, into `list`.
    void Draw(Hud::BarLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // Whether the mouse is in that zone of any of the four (`index` -1 for a zone that is not one of a list, or for any
    // of its items).
    [[nodiscard]] bool InZone(std::string_view zone, int index = -1) const;
    // The box of that zone, in the bar's canvas units, from the first of the four that has it; none if no document
    // shows it.
    [[nodiscard]] std::optional<Gui::GuiBox> ZoneBox(std::string_view zone, int index = -1) const;

private:
    BarWindows();
    // Where the documents have the skills of `view`'s open list, and which of them has the mouse.
    [[nodiscard]] std::vector<Hud::SkillPlace> PlacesOfTheSkills(const Hud::BarView& view) const;

    // Before the layers, which read it.
    BarModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
