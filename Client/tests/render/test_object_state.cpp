#include "Models/ObjectState.h"

#include <gtest/gtest.h>

// The object's special values for RenderBody (+0x64 and +0x58). What 0x607b60 builds per item is in
// Client/tests/scenes/test_item_object.cpp.
namespace
{
using Client::Models::EveryMeshBlends;
using Client::Models::NoBlendMesh;
using Client::Models::NoHiddenMesh;
using Client::Models::ObjectState;

// −2 is "every mesh" for 0x4ecc30 (below −1); −1, none.
TEST(ObjectStateTest, TheBlendMeshHasTwoSpecialValues)
{
    EXPECT_EQ(EveryMeshBlends, -2);
    EXPECT_EQ(NoBlendMesh, -1);
    EXPECT_EQ(NoHiddenMesh, -1);
    EXPECT_EQ(ObjectState{}, (ObjectState{NoBlendMesh, 1.0f, {}, NoHiddenMesh}));
}

} // namespace
