#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ZenText.h"

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The NPC shop, the warehouse and window 0x2000 as plain data (interface step 6, shop Task 5): what each one reads of
// the game at its turn in the frame, with its rand() and its writes, for its document to show. Texts in UTF-8, as the
// game composes them; an amount's color is a kind.
namespace Client::Npc
{
// The colors the windows' texts go out in (0x6c8e5c and 0x6c8e64): the fills leave them in the DC.
inline constexpr Render::Text::TextColors WindowTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                            .background = Render::PackedColor{0xff141414u}};
// The repair-all price, the stored zen and the warehouse fee.
inline constexpr Render::Text::TextColors WindowPriceColors{.text = Render::PackedColor{0xff96dcffu},
                                                            .background = Render::PackedColor{0xff282828u}};
inline constexpr Render::Text::TextColors VaultFeeLabelColors{.text = Render::PackedColor{0xff0000ffu},
                                                              .background = Render::PackedColor{0xff282828u}};
inline constexpr Render::Text::TextColors VaultButtonColors{.text = Render::PackedColor{0xffffffffu},
                                                            .background = Render::PackedColor{0xff000000u}};
// What a help's box leaves: white on a transparent background.
inline constexpr Render::Text::TextColors AfterTheHelpColors{.text = Render::PackedColor{0xffffffffu}};
inline constexpr Render::Text::TextColors AgreementColors{.text = Render::PackedColor{0xffd2e6ffu}};

[[nodiscard]] constexpr Render::PackedColor AgreementLabelColor(bool accepted)
{
    return Render::PackedColor{accepted ? 0xff0096d4u : 0xff67bfdfu};
}

struct ShopView
{
    std::vector<Ui::GridCell> cells; // 8 × 15, by rows
    std::string title;
    std::string tax;
    bool buying = false;  // repairCursor at 0
    bool selling = false; // at 1
    Ui::HelpView buyHelp;
    Ui::HelpView sellHelp;
    // The rest only with field78abb09.
    bool repairs = false;
    bool repairing = false;
    bool repairAllPressed = false; // the click its fill spent
    Ui::HelpView repairHelp;
    Ui::HelpView repairAllHelp;
    std::string priceLabel;
    std::string price;
    Ui::ZenKind priceKind{};

    friend bool operator==(const ShopView&, const ShopView&) = default;
};

struct VaultButtonView
{
    bool pressed = false;
    Ui::HelpView help;

    friend bool operator==(const VaultButtonView&, const VaultButtonView&) = default;
};

struct VaultView
{
    std::vector<Ui::GridCell> cells;
    std::string title;
    bool locked = false;
    std::string zenLabel;
    std::string zen;
    Ui::ZenKind zenKind{};
    std::string feeLabel;
    std::string fee;
    VaultButtonView deposit;
    VaultButtonView withdraw;
    VaultButtonView lock;
    bool keypadOpen = false; // the lock drawn pressed once more

    friend bool operator==(const VaultView&, const VaultView&) = default;
};

struct AgreementView
{
    std::array<std::string, 8> lines;
    bool accepted = false;
    std::string acceptance;
    std::string acceptLabel;
    std::string backLabel;

    friend bool operator==(const AgreementView&, const AgreementView&) = default;
};

// Each shows its window and gives back where its boxes are, or nothing to keep the last ones. Without one, the shop is
// not drawn, and the warehouse and window 0x2000 are drawn by Npc/NpcWindowViewDrawing.h.
struct NpcWindowPorts
{
    std::function<std::optional<Kernel::ShopLayout>(const ShopView& view)> showShop;
    std::function<std::optional<Kernel::VaultLayout>(const VaultView& view)> showVault;
    std::function<std::optional<Kernel::AgreementLayout>(const AgreementView& view)> showAgreement;
};
} // namespace Client::Npc
