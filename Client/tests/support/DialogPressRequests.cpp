#include "Kernel/ActorState.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The requests the server makes (0x77 party, 0x78 trade, 0x7f war), opened by the packet that opens them, and the
// number boxes (0x7d, 0x95) and the money box (0x73), answered with each button, Enter and Esc.
namespace Client::Tests
{
namespace
{
using Input::Key;

// 0x62a7f7: the yes and the no, 0x46 × 0x15 at y 0x62; the narrow ones of 0x7d and 0x95 are 0x28 wide.
Box YesBox()
{
    return BoxOfSize(0xea, 0x62, 0x46, 0x15);
}
Box NoBox()
{
    return BoxOfSize(0x14e, 0x62, 0x46, 0x15);
}
} // namespace

// The party request: the inviter must be in the viewport with the key the packet names (hand-written fields, as Task
// 1's state: no opener puts an actor in the viewport).
Opener OpenTheParty()
{
    return [](DialogPressScene& scene)
    {
        Kernel::ActorState& inviter = scene.World().Actors()[7];
        inviter.alive = true;
        inviter.key = 0x8456;
        const std::string name = "\xD1"
                                 "and\xFA";
        for (std::size_t at = 0; at < name.size(); ++at)
            inviter.name[at] = static_cast<std::byte>(static_cast<unsigned char>(name[at]));
        scene.Packet(BytesOf({0xc1, 0x05, 0x40, 0x84, 0x56}));
    };
}

Opener OpenTheTrade()
{
    return [](DialogPressScene& scene)
    {
        std::vector<std::byte> packet = BytesOf({0xc1, 0x0d, 0x36});
        const std::vector<std::byte> name = NameOfSize("ABCDEFGHIJ", 10);
        packet.insert(packet.end(), name.begin(), name.end());
        scene.Packet(std::move(packet));
    };
}

namespace
{
Opener OpenTheWar(int type)
{
    return [type](DialogPressScene& scene)
    {
        std::vector<std::byte> packet = BytesOf({0xc1, 0x0c, 0x61});
        const std::vector<std::byte> name = NameOfSize("Teros", 8);
        packet.insert(packet.end(), name.begin(), name.end());
        packet.push_back(static_cast<std::byte>(type));
        scene.Packet(std::move(packet));
    };
}

// One request: each button's edges, the answer's packet, Enter (the step reads only Esc for the no: it goes to the
// chat) and Esc.
void AddARequest(std::vector<PressCase>& cases, const std::string& base, const Opener& open, const Box& yes,
                 const Box& no, Core::PixelSize screen, const Reach& answerYes, const Reach& answerNo)
{
    Append(cases, EdgeCases(base + " yes", open, yes, screen, answerYes, true));
    Append(cases, EdgeCases(base + " no", open, no, screen, answerNo, true));
    cases.push_back(CaseOf(base + " enter", open, KeyPress(Key::Enter), EnterGoesToTheChat()));
    cases.push_back(CaseOf(base + " escape", open, KeyPress(Key::Escape), answerNo));
}
} // namespace

std::vector<PressCase> RequestCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    // C1 06 41 result key (the party), C1 04 37 result (the trade) and C1 04 61 result (the war), as the server gets
    // them.
    AddARequest(cases, "request-77-party", OpenTheParty(), YesBox(), NoBox(), screen,
                Reach{.open = 0, .sent = {"c10641018456"}, .sound = true},
                Reach{.open = 0, .sent = {"c10641008456"}, .sound = true});
    AddARequest(cases, "request-78-trade", OpenTheTrade(), YesBox(), NoBox(), screen,
                Reach{.open = 0, .sent = {"c1043701"}, .sound = true},
                Reach{.open = 0, .sent = {"c1043700"}, .sound = true});
    for (const int type : {0, 1})
    {
        AddARequest(cases, std::format("request-7f-war-type-{}", type), OpenTheWar(type), YesBox(), NoBox(), screen,
                    Reach{.open = 0, .sent = {"c1046101"}, .sound = true},
                    Reach{.open = 0, .sent = {"c1046100"}, .sound = true});
    }
    return cases;
}
} // namespace Client::Tests
