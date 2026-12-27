#pragma once

#include "ChaosMix/ChaosBoxView.h"
#include "ChaosMix/ChaosMixState.h"
#include "Gui/ChaosBoxWindows.h"
#include "Gui/KeypadWindows.h"
#include "Gui/TrainerWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Warehouse/KeypadView.h"
#include "Warehouse/WarehouseKeypad.h"
#include "support/BarArt.h"
#include "support/ChaosScenes.h"
#include "support/GuiParity.h"
#include "support/KeypadScenes.h"
#include "support/PortedBar.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"
#include "support/TrainerScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// The documents of the chaos box, of the warehouse's keypad and of the pet trainer as the tests that are the same for
// all see them (shop Tasks 15 and 16).
namespace Client::Tests
{
inline constexpr std::array<std::uint16_t, 6> ChaosBoxArtSlots{0x104, 0x105, 0x115, 0x116, 0x124, 0x125};
inline constexpr std::array<std::uint16_t, 12> KeypadArtSlots{0xf1, 0xf2, 0xf3, 0xf4,  0xfb,  0xfc,
                                                              0xfd, 0xfe, 0xff, 0x100, 0x115, 0x116};

inline constexpr std::array<std::uint16_t, 11> TrainerArtSlots{0xf0,  0xfb,  0xfc,  0x104, 0x105, 0x115,
                                                               0x116, 0x117, 0x118, 0x124, 0x125};

// The trainer's two documents: `View` picks the menu's and the recovery's or the box's, and the states of its own.
template <typename ShownView> struct TrainerDocument
{
    using Windows = GameGui::TrainerWindows;
    using View = ShownView;
    using Layout = Kernel::TrainerLayout;
    // The data's folder and the style sheet, which the two documents share.
    static constexpr std::string_view Folder = "entrenador";
    static constexpr bool Box = std::is_same_v<View, PetTrainer::TrainerBoxView>;
    // A mix in the box; both pets in the recovery.
    static constexpr std::string_view OpenState = Box ? "entrenador-caja-caballo" : "entrenador-las-dos";
    static constexpr std::span<const std::uint16_t> ArtSlots{TrainerArtSlots};

    [[nodiscard]] static std::vector<PieceState> States()
    {
        std::vector<PieceState> states = TrainerStates();
        std::erase_if(states,
                      [](const PieceState& state) { return state.name.starts_with("entrenador-caja-") != Box; });
        return states;
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return ReadRecordedCases(quads);
    }

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        std::optional<View> view;
        const auto keep = [&view](const View& shown)
        {
            view = shown;
            return std::optional<Layout>{};
        };
        PetTrainer::TrainerPorts& ports = scene.world.States().npcWindows.trainerPorts;
        if constexpr (Box)
            ports.showBox = keep;
        else
            ports.showSmall = keep;
        static_cast<void>(DrawTheTrainerPiece(scene, state));
        ports = {};
        return view;
    }

    static void GiveTheArt(const ShopScene& /*scene*/, SkinDocuments& /*documents*/) {}

    [[nodiscard]] static std::vector<DrawnVertex> Vertices(const SkinDocuments& documents, const BarArt& art)
    {
        return GuiVertices(documents.list, documents.store, art);
    }
};

using TrainerMenuDocument = TrainerDocument<PetTrainer::TrainerSmallView>;
using TrainerBoxDocument = TrainerDocument<PetTrainer::TrainerBoxView>;

struct ChaosBoxDocument
{
    using Windows = GameGui::ChaosBoxWindows;
    using View = ChaosMix::ChaosBoxView;
    using Layout = Kernel::ChaosBoxLayout;
    static constexpr std::string_view Folder = "caos";
    // A mix with its button.
    static constexpr std::string_view OpenState = "caos-mas-10";
    static constexpr std::span<const std::uint16_t> ArtSlots{ChaosBoxArtSlots};

    [[nodiscard]] static std::vector<PieceState> States()
    {
        return ChaosBoxStates();
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return ReadRecordedCases(quads);
    }

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        std::optional<View> view;
        scene.world.States().chaosMix.ports.show = [&view](const View& shown)
        {
            view = shown;
            return std::optional<Layout>{};
        };
        static_cast<void>(DrawTheChaosPiece(scene, state));
        scene.world.States().chaosMix.ports = {};
        return view;
    }

    static void GiveTheArt(const ShopScene& /*scene*/, SkinDocuments& /*documents*/) {}

    [[nodiscard]] static std::vector<DrawnVertex> Vertices(const SkinDocuments& documents, const BarArt& art)
    {
        return GuiVertices(documents.list, documents.store, art);
    }
};

struct KeypadDocument
{
    using Windows = GameGui::KeypadWindows;
    using View = Warehouse::KeypadView;
    using Layout = Kernel::KeypadLayout;
    static constexpr std::string_view Folder = "teclado";
    static constexpr std::string_view OpenState = "teclado-escrito-4";
    static constexpr std::span<const std::uint16_t> ArtSlots{KeypadArtSlots};
    // The recording draws the keypad with the batch's own transform, the screen stretched; the game gives the document
    // the Hud canvas, which the scene tests check.
    static constexpr Render::Canvas Space = Render::Canvas::Stretch;

    [[nodiscard]] static std::vector<PieceState> States()
    {
        std::vector<PieceState> states;
        for (KeypadState& state : KeypadStates())
            states.push_back({.name = state.name, .setUp = state.setUp, .sameAs = state.sameAs});
        return states;
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return ReadRecordedCases(quads);
    }

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        std::optional<View> view;
        const Warehouse::KeypadPorts ports{.show = [&view](const View& shown)
                                           {
                                               view = shown;
                                               return std::optional<Layout>{};
                                           }};
        state.setUp(scene);
        Ui::GameHudContext context = ShopContextOf(scene);
        const auto drawn = Warehouse::DrawTheKeypad(context, scene.world.States().npcWindows, &ports);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
        return view;
    }

    static void GiveTheArt(const ShopScene& /*scene*/, SkinDocuments& /*documents*/) {}

    [[nodiscard]] static std::vector<DrawnVertex> Vertices(const SkinDocuments& documents, const BarArt& art)
    {
        return GuiVertices(documents.list, documents.store, art);
    }
};
} // namespace Client::Tests
