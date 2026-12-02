#include "PersonalShop/PersonalShopLists.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Protocol/PersonalShop/PersonalShop.h"
#include "Items/InventoryMoves.h"
#include "Items/OwnItemPlacement.h"
#include "Social/PersonalShopTitles.h"
#include "Social/SocialEvents.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/ShopTitles.h"

#include <array>
#include <cstdint>
#include <format>
#include <string>
#include <utility>

namespace Client::PersonalShop
{
namespace
{
namespace Shop = Protocol::PersonalShop;

// The padding and the serial of a C3 (0x40b0a0).
constexpr std::uint32_t C3Randoms = 2;
// 0x5eb910..0x5eb92a: the shop dialogs that 0x5eb020 closes (the 0x94 with 0x78abb14 at 5).
constexpr std::int32_t ShopPriceDialog = 0x91;
constexpr std::int32_t ShopWarningDialog = 0x94;
constexpr std::int32_t ShopWarningKind = 5;
} // namespace

Core::Expected<void, std::string> OpenThePersonalShop(Kernel::WorldState& world, Crt::CrtRandom& random, Ui::PanelId id,
                                                      const Social::GamePacketSender& send)
{
    Kernel::PersonalShopState& shops = world.Runtime().personalShop;
    if (shops.mode != Kernel::NoShopView)
    {
        // 0x65ac75 and 0x65b347: the log 0x6d67dc and the C1 04 F3 10 with the XOR32, in C3.
        if (!send)
            return Core::Unexpected(std::format("{}: el C1 04 F3 10 al abrir la tienda sin el cable",
                                                id == Ui::PersonalShopPanel ? "0x65ac87" : "0x65b359"));
        random.Discard(C3Randoms);
        send(Shop::WriteInventoryRequest());
    }
    // 0x65b194..0x65b210 and 0x65b888..0x65ba2a: the two 0x10-byte std::maps, only if both pointers are at 0.
    if (!shops.pricesBuilt)
    {
        shops.ownPrices.clear();
        shops.otherPrices.clear();
        shops.pricesBuilt = true;
    }
    shops.mode = id == Ui::PersonalShopPanel ? Kernel::OwnShopView : Kernel::OtherShopView;
    return {};
}

void ResetThePersonalShops(Kernel::PersonalShopState& shops)
{
    shops.ownOpen = 0;
    shops.mode = Kernel::NoShopView;
    shops.dialogMode = 0;
    shops.ownTitle.clear();
    shops.titles.clear();
    shops.ownPrices.clear();
    shops.otherPrices.clear();
    shops.pricesBuilt = false;
}

Core::Expected<void, std::string> CloseThePersonalShop(Kernel::WorldState& world, Crt::CrtRandom& random,
                                                       const Social::GamePacketSender& send)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::PersonalShopState& shops = runtime.personalShop;
    if (shops.mode == Kernel::OtherShopView)
    {
        // 0x5eb052..0x5eb066: the own grid comes back from its copy.
        world.Inventory().secondCells = shops.ownGridBackup;
        // 0x5eb069..0x5eb0e5: the title of the hero's sign (0x743a170) or empty.
        const auto title = shops.titles.find(runtime.hero);
        shops.ownTitle = Kernel::HasShopTitle(shops, runtime.hero) ? title->second.title : std::string{};
        // 0x5eb0ec..0x5eb90f: with the owner's key, C1 10 3F 07 with their key and name, in C3.
        if (shops.ownerKey != 0)
        {
            if (!send)
                return Core::Unexpected(std::string("0x5eb0fa: el 3F 07 al cerrar la tienda de otro sin el cable"));
            random.Discard(C3Randoms);
            send(Shop::WriteViewClosed(shops.ownerKey, shops.ownerName));
        }
    }
    Ui::DialogState& dialogs = runtime.dialogs;
    if (dialogs.current == ShopPriceDialog ||
        (dialogs.current == ShopWarningDialog && runtime.trade.warningKind == ShopWarningKind))
        Ui::PushDialog(dialogs, 0);
    shops.mode = Kernel::NoShopView;
    shops.ownerKey = 0;
    shops.ownerName = {};
    return {};
}

PersonalShopPanels::PersonalShopPanels(Kernel::WorldState& world, Crt::CrtRandom& random, Social::GamePacketSender send)
    : m_world(world), m_random(random), m_send(std::move(send))
{
}

Core::Expected<void, std::string> PersonalShopPanels::Opened(Ui::PanelId id, std::uint32_t /*auxiliary*/,
                                                             const Ui::GameUiContext* /*frame*/)
{
    return OpenThePersonalShop(m_world, m_random, id, m_send);
}

Core::Expected<bool, std::string> PersonalShopPanels::Closing(Ui::PanelId /*id*/, bool /*aux*/)
{
    if (auto closed = CloseThePersonalShop(m_world, m_random, m_send); !closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return true;
}
} // namespace Client::PersonalShop
