#pragma once

#include "Core/Expected.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"

#include <string>
#include <variant>
#include <vector>

// The old windows' walk with a `show` that keeps each window's view, for the tests of what the walk reads and writes
// and of what it hands to the documents (the pictures are test_season1_friends's and test_friend_pixels's).
namespace Client::Tests
{
struct WalkedViews
{
    std::vector<Ui::OldWindowView> views;

    // The first view of this kind of content, or null.
    template <typename Content> [[nodiscard]] const Content* First() const
    {
        for (const Ui::OldWindowView& view : views)
        {
            if (const auto* content = std::get_if<Content>(&view.content))
                return content;
        }
        return nullptr;
    }
};

// 0x490390's walk and then 0x637680's window list, each window's view kept in order. Stops at the first error.
[[nodiscard]] inline Core::Expected<void, std::string> WalkTheViews(Ui::OldWindowManager& manager,
                                                                    const Ui::OldWindowDrawContext& context,
                                                                    const Ui::OldWindowDrawView& view,
                                                                    WalkedViews& walked)
{
    const auto keep = [&walked](const Ui::OldWindowView& shown) { walked.views.push_back(shown); };
    if (auto windows = Ui::WalkTheOldWindows(manager, context, view, keep); !windows.HasValue())
        return windows;
    return Ui::WalkTheWindowList(manager, context, view, keep);
}

// 0x637680's window list alone, its view kept.
[[nodiscard]] inline Core::Expected<void, std::string> WalkTheListView(Ui::OldWindowManager& manager,
                                                                       const Ui::OldWindowDrawContext& context,
                                                                       const Ui::OldWindowDrawView& view,
                                                                       WalkedViews& walked)
{
    return Ui::WalkTheWindowList(manager, context, view,
                                 [&walked](const Ui::OldWindowView& shown) { walked.views.push_back(shown); });
}
} // namespace Client::Tests
