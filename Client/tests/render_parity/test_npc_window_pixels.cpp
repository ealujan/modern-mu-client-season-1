#include "Core/PixelSize.h"
#include "support/NpcWindowDocuments.h"
#include "support/WindowPixels.h"

#include <gtest/gtest.h>

// The NPC shop, the warehouse and window 0x2000 drawn by season1's documents are the ported windows
// (support/WindowPixels.h), at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

class NpcWindowPixelsTest : public WindowPixelsTest
{
};

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1024x768)
{
    ExpectTheSamePixelsOn<ShopDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1920x1080)
{
    ExpectTheSamePixelsOn<ShopDocument>(FullHd);
}

TEST_F(NpcWindowPixelsTest, TheVaultDocumentDrawsThePortedVaultAt1024x768)
{
    ExpectTheSamePixelsOn<VaultDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheVaultDocumentDrawsThePortedVaultAt1920x1080)
{
    ExpectTheSamePixelsOn<VaultDocument>(FullHd);
}

TEST_F(NpcWindowPixelsTest, TheAgreementDocumentDrawsThePortedWindow2000At1024x768)
{
    ExpectTheSamePixelsOn<AgreementDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheAgreementDocumentDrawsThePortedWindow2000At1920x1080)
{
    ExpectTheSamePixelsOn<AgreementDocument>(FullHd);
}
} // namespace
} // namespace Client::Tests
