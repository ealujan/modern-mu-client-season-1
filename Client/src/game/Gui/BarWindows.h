#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstddef>
#include <memory>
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

// The model "bar": each field of a Hud::BarView under its name, a member's member joined in camel case
// (life.help.shown is lifeHelpShown, skill.art is skillArt) and quickSlotCounts[i] as quickSlotCount<i>. Its floats
// reach quads and are exact (GuiModel::BindExact). skillList and ravenOrders are lists of records whose items carry a
// BarSkill's fields under their own names (item.art, item.cell...). Its zones are the bar's places the game asks about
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
    // The layer's fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(Hud::BarLayer layer, const Hud::BarView& view);

private:
    Gui::GuiModel m_model{std::string(BarModelName)};
    // What the documents show.
    Hud::BarView m_shown;
    std::vector<Gui::GuiRecord> m_skillList;
    std::vector<Gui::GuiRecord> m_ravenOrders;
};

class GAME_API BarWindows
{
public:
    // The bar's four documents bound to one model "bar", as one set that passes every press (GuiHost::OpenSet): the
    // skin's when it brings any of them (the ones it lacks draw nothing and name no zone), season1's when it brings
    // none or when one of the skin's does not load. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<BarWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~BarWindows();
    BarWindows(const BarWindows&) = delete;
    BarWindows& operator=(const BarWindows&) = delete;
    BarWindows(BarWindows&&) = delete;
    BarWindows& operator=(BarWindows&&) = delete;

    // The layer's fields from `view` (Changed for what differs), the four windows laid out on `canvas` (Place) and the
    // layer's updated (GuiHost::Update(window)): its zones answer from now on.
    void Show(Hud::BarLayer layer, const Hud::BarView& view, const Render::CanvasTransform& canvas);
    // Each of the four not on `canvas` laid out there (GuiHost::Place), with what it last showed: their zones answer
    // there from now on.
    void Place(const Render::CanvasTransform& canvas);
    // The layer's window, as last shown, into `list`.
    void Draw(Hud::BarLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // Whether the mouse is in that zone of any of the four (`index` -1 for a zone that is not one of a list, or for any
    // of its items).
    [[nodiscard]] bool InZone(std::string_view zone, int index = -1) const;

private:
    static constexpr std::size_t LayerCount = 4;

    explicit BarWindows(Gui::GuiHost& host);

    Gui::GuiHost& m_host;
    // Before the windows, which read it.
    BarModel m_model;
    std::array<Gui::WindowId, LayerCount> m_windows{};
    std::size_t m_open = 0;
};
} // namespace Client::GameGui
