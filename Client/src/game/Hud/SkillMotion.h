#pragma once

#include "GameApi.h"
#include "Hud/BarView.h"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// How the bar's skill changes and how its list opens and closes: MuRet's own, worked out from the bar's successive
// views, for a document that slides an icon after the other and deals the list's cells out.
namespace Client::Hud
{
// Where the bar's document has a skill of the open list or a raven's order, in the bar's units, and whether the mouse
// is on it. `slot` is its BarSkill's.
struct SkillPlace
{
    int slot = 0;
    float left = 0.0f;
    float top = 0.0f;
    bool pointed = false;

    friend bool operator==(const SkillPlace&, const SkillPlace&) = default;
};

// A skill of the list and the corner of its place, 0, 0 while no document has one.
struct SkillCard
{
    BarSkill skill;
    float left = 0.0f;
    float top = 0.0f;
};

struct SkillMotion
{
    // The skill that leaves the bar while the hero's comes in; without art when none does.
    BarSkill before;
    // How far the change has gone: 0 with the one before still in its place, 1 with the hero's; it goes a little past 1
    // before it stops there.
    float belt = 1.0f;
    // The side that the hero's comes from: 1 the right, when it is later in the list, and -1 the left.
    int side = 1;
    // Since the change started, for ChangedMs; else -1.
    float changeSeconds = -1.0f;

    // The list, while it is open and until it has closed: a view has none from the moment it closes.
    bool listShown = false;
    std::vector<SkillCard> list;
    std::vector<SkillCard> orders;
    // 0 with the list down behind the bar, 1 with it at its height.
    float rise = 0.0f;
    // 0 with its cells one over the other, 1 with each in its place; a little past 1 on the way.
    float spread = 0.0f;
    // The slot of the one under the mouse, and as the list closes of the one that was; -1 without one.
    int pointed = -1;
    // The list closes because a skill was chosen.
    bool chosen = false;
    // The corner of the place that is marked: the one under the mouse or, with none, the hero's skill's. It slides from
    // one to another.
    bool markShown = false;
    float markLeft = 0.0f;
    float markTop = 0.0f;
};

class GAME_API SkillWatch
{
public:
    static constexpr std::uint32_t BeltMs = 420;
    static constexpr std::uint32_t ChangedMs = 1250;
    // The change waits for the list that closes with it.
    static constexpr std::uint32_t BeltWaitMs = 80;
    static constexpr std::uint32_t RiseMs = 160;
    static constexpr std::uint32_t SpreadWaitMs = 70;
    static constexpr std::uint32_t SpreadMs = 290;
    // From the moment that the list closes, and with a skill chosen ChosenWaitMs later: its cells gather, and they
    // fall.
    static constexpr std::uint32_t ChosenWaitMs = 70;
    static constexpr std::uint32_t GatherMs = 200;
    static constexpr std::uint32_t FallWaitMs = 60;
    static constexpr std::uint32_t FallMs = 180;
    static constexpr std::uint32_t MarkMs = 100;
    // A bar nobody drew for longer than this (a map that loads) comes back settled.
    static constexpr std::uint32_t UnseenMs = 250;

    // The skills of `view` at its clock (GetTickCount's, which wraps), with the places that the document gives those of
    // the open list. The first look settles them with nothing moving, and so does one with no skill before it.
    [[nodiscard]] SkillMotion Look(const BarView& view, std::span<const SkillPlace> places);

private:
    enum class ListState : std::uint8_t
    {
        Closed,
        Open,
        Closing,
    };

    struct Corner
    {
        float left = 0.0f;
        float top = 0.0f;
    };

    void Change(const BarSkill& skill, std::uint32_t now, std::uint32_t wait);
    void OpenTheList(std::uint32_t now, bool settled);
    void CloseTheList(std::uint32_t now, bool chosen);
    void DealTheList(const BarView& view, std::span<const SkillPlace> places);
    void Mark(const BarView& view, std::span<const SkillPlace> places, std::uint32_t now);
    [[nodiscard]] float RiseAt(std::uint32_t now) const;
    [[nodiscard]] float SpreadAt(std::uint32_t now) const;
    [[nodiscard]] Corner MarkAt(std::uint32_t now) const;
    void PutTheChange(SkillMotion& motion, std::uint32_t now) const;
    void PutTheList(SkillMotion& motion, std::uint32_t now) const;

    std::optional<std::uint32_t> m_lastLook;
    // The hero's at the last look.
    std::optional<BarSkill> m_skill;

    std::optional<std::uint32_t> m_changedAt;
    std::uint32_t m_changeWait = 0;
    BarSkill m_before;
    int m_side = 1;

    ListState m_state = ListState::Closed;
    // When it started to open or to close, and how it was then.
    std::uint32_t m_listAt = 0;
    std::uint32_t m_closeWait = 0;
    float m_riseFrom = 0.0f;
    float m_spreadFrom = 0.0f;
    std::vector<SkillCard> m_list;
    std::vector<SkillCard> m_orders;
    int m_pointed = -1;
    bool m_chosen = false;

    // The mark: from `m_markFrom` at `m_markAt` to `m_mark`.
    std::optional<Corner> m_mark;
    int m_markSlot = -1;
    Corner m_markFrom;
    std::uint32_t m_markAt = 0;
};
} // namespace Client::Hud
