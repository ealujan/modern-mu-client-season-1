#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Ui/OldControls.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The number boxes (0x7d, 0x95) and the money box (0x73): the number typed, each answer, Enter and Esc; the zen typed
// with and without the trade open.
namespace Client::Tests
{
namespace
{
using Input::Key;

Box NarrowYesBox()
{
    return BoxOfSize(0x143, 0x62, 0x28, 0x15);
}
Box NarrowNoBox()
{
    return BoxOfSize(0x175, 0x62, 0x28, 0x15);
}
Box MoneyOkBox()
{
    return BoxOfSize(0x11c, 0x62, 0x162 - 0x11c, 0x77 - 0x62);
}

void AddANumberBox(std::vector<PressCase>& cases, int id, Core::PixelSize screen, const std::string& sent)
{
    const std::string base = std::format("number-{:02x}", id);
    const std::string empty = base + "-empty";
    const Opener typed = OpenStateThen(empty, TypeText("1234567"));
    // The buttons of these boxes do not light with the mouse over them: no `lights`.
    cases.push_back(
        CaseOf(base + " type", OpenState(empty), TypeText("1234567"), Reach{.open = id, .line = "edits=0,7"}));
    Append(cases, EdgeCases(base + " yes", typed, NarrowYesBox(), screen, Reach{.open = 0, .sent = {sent}}, false));
    // 0x7d's no clears the number but not the EDIT (Q-C1295): the seven digits stay in the field.
    Append(cases, EdgeCases(base + " no", typed, NarrowNoBox(), screen,
                            Reach{.open = 0, .noPacket = true, .line = "edits=0,7"}, false));
    cases.push_back(CaseOf(base + " enter", typed, KeyPress(Key::Enter), Reach{.open = id, .noPacket = true}));
    cases.push_back(CaseOf(base + " escape", typed, KeyPress(Key::Escape), Reach{.open = 0, .noPacket = true}));
}

// The own zen of the hero, enough for the amounts typed (the record is the character's, no opener sets it).
constexpr std::uint32_t HeroZen = 5'000'000;

// The trade open, as the answer 1 of the server opens it (C1 14 37), and then the money box.
Opener OpenTheTradeThen(const Opener& next)
{
    return [next](DialogPressScene& scene)
    {
        std::vector<std::byte> packet = BytesOf({0xc1, 0x14, 0x37, 0x01});
        const std::vector<std::byte> name = NameOfSize("Arbusto", 10);
        packet.insert(packet.end(), name.begin(), name.end());
        for (const std::byte tail : BytesOf({0x90, 0x01, 0x78, 0x56, 0x34, 0x12}))
            packet.push_back(tail);
        scene.Packet(std::move(packet));
        scene.World().Dialogs() = Ui::DialogState{};
        next(scene);
    };
}

// The money box of `mark` with `typed` in its field: typed by the keyboard, or, for more digits than the field takes
// (8), written in the EDIT as Task 1's states do (no opener of the box lets more in).
Opener OpenTheMoney(bool withTheTrade, int mark, const std::string& typed, bool written)
{
    const Opener open = [mark, typed, written](DialogPressScene& scene)
    {
        scene.OpenTheState("money-empty");
        // The mark (0x78abacc) says what the zen is for: no opener of the box is exported (the state mirrors them).
        scene.World().Trade().field78abacc = mark;
        scene.World().OwnCharacter().zen = HeroZen;
        scene.World().OwnCharacter().warehouseZen = HeroZen;
        if (written)
            Ui::TypeInTheEdit(scene.World().ChatInput().dialogEdit, typed);
        else
            static_cast<void>(scene.PlayThePress(TypeText(typed), "typed"));
    };
    return withTheTrade ? OpenTheTradeThen(open) : open;
}

void AddTheMoney(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    cases.push_back(
        CaseOf("money type", OpenState("money-empty"), TypeText("500000"), Reach{.open = 0x73, .line = "edits=6,0"}));
    // Only Enter takes the zen: the OK's click does nothing, and Esc neither.
    Append(cases, EdgeCases("money ok-click", OpenState("money-mark-0-typed"), MoneyOkBox(), screen,
                            Reach{.nothing = true}, false));
    cases.push_back(CaseOf("money escape", OpenState("money-mark-0-typed"), KeyPress(Key::Escape),
                           Reach{.open = 0x73, .noPacket = true}));
    for (const bool withTheTrade : {true, false})
    {
        const std::string where = withTheTrade ? "trade" : "warehouse";
        for (const int mark : {0, 1, 2})
        {
            cases.push_back(CaseOf(std::format("money enter {} mark-{}", where, mark),
                                   OpenTheMoney(withTheTrade, mark, "500000", false), KeyPress(Key::Enter),
                                   Reach{.open = 0, .sent = {withTheTrade ? "c1083a" : "c10881"}}));
        }
        cases.push_back(CaseOf("money enter not-enough " + where, OpenTheMoney(withTheTrade, 0, "99999999", false),
                               KeyPress(Key::Enter), Reach{.open = 0x74, .noPacket = true}));
        if (!withTheTrade)
        {
            // Withdrawing (the mark is not 0): more than the warehouse has is the 0x74.
            cases.push_back(CaseOf("money enter not-enough withdraw", OpenTheMoney(false, 1, "6000000", false),
                                   KeyPress(Key::Enter), Reach{.open = 0x74, .noPacket = true}));
        }
        cases.push_back(CaseOf("money enter over-100000000 " + where, OpenTheMoney(withTheTrade, 0, "100000001", true),
                               KeyPress(Key::Enter), Reach{.open = 0x75, .noPacket = true}));
        cases.push_back(CaseOf("money enter 100000000 " + where, OpenTheMoney(withTheTrade, 0, "100000000", true),
                               KeyPress(Key::Enter), Reach{.open = 0x74, .noPacket = true}));
    }
}
} // namespace

std::vector<PressCase> NumberAndMoneyCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    AddANumberBox(cases, 0x7d, screen, "c11753");
    AddANumberBox(cases, 0x95, screen, "c1108301");
    AddTheMoney(cases, screen);
    return cases;
}
} // namespace Client::Tests
