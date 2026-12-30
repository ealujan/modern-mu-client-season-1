#include "Hud/SkillMotion.h"

#include "Hud/BarView.h"
#include "Hud/Easing.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::Hud
{
namespace
{
bool HasTheIconOf(const BarSkill& a, const BarSkill& b)
{
    return a.art == b.art && a.cell == b.cell;
}

const SkillPlace* PlaceOf(std::span<const SkillPlace> places, int slot)
{
    const auto place = std::ranges::find(places, slot, &SkillPlace::slot);
    return place == places.end() ? nullptr : &*place;
}

// Up to a sixteenth past the end by its first 0.72, and back.
float BeltAt(float progress)
{
    constexpr float Turn = 0.72f;
    constexpr float Past = 0.06f;
    if (progress < Turn)
        return (1.0f + Past) * Smooth(progress / Turn);
    return 1.0f + Past * (1.0f - Smooth((progress - Turn) / (1.0f - Turn)));
}

// Slowing down, a little past the end and back.
float SpreadOf(float progress)
{
    const float left = SlowingDown(progress) - 1.0f;
    return 1.0f + 1.5f * left * left * left + 0.5f * left * left;
}

std::vector<SkillCard> CardsOf(const std::vector<BarSkill>& skills, std::span<const SkillPlace> places,
                               const std::vector<SkillCard>& before)
{
    std::vector<SkillCard> cards;
    cards.reserve(skills.size());
    for (const BarSkill& skill : skills)
    {
        SkillCard card{.skill = skill};
        if (const SkillPlace* place = PlaceOf(places, skill.slot))
        {
            card.left = place->left;
            card.top = place->top;
        }
        else if (const auto known = std::ranges::find_if(before, [&skill](const SkillCard& each)
                                                         { return each.skill.slot == skill.slot; });
                 known != before.end())
        {
            card.left = known->left;
            card.top = known->top;
        }
        cards.push_back(std::move(card));
    }
    return cards;
}

void ChooseIn(std::vector<SkillCard>& cards, int slot)
{
    for (SkillCard& card : cards)
        card.skill.chosen = card.skill.slot == slot;
}
} // namespace

SkillMotion SkillWatch::Look(const BarView& view, std::span<const SkillPlace> places)
{
    const std::uint32_t now = view.clock;
    const bool seen = m_lastLook.has_value() && now - *m_lastLook <= UnseenMs && view.skillShown;
    m_lastLook = now;
    if (!seen)
    {
        m_skill.reset();
        m_changedAt.reset();
        m_state = ListState::Closed;
        m_mark.reset();
    }
    if (!view.skillShown)
        return {};

    const bool closes = m_state == ListState::Open && !view.skillListOpen;
    // Under the mouse, the hero's own one can be chosen too.
    const bool chosen = m_pointed >= 0 || (m_skill.has_value() && m_skill->slot != view.skill.slot);
    if (m_skill && !m_skill->art.empty() && !view.skill.art.empty() && !HasTheIconOf(*m_skill, view.skill))
        Change(view.skill, now, closes ? BeltWaitMs : 0);
    else if (m_skill && m_skill->art.empty() != view.skill.art.empty())
        m_changedAt.reset();
    m_skill = view.skill;
    if (m_changedAt && now - *m_changedAt >= m_changeWait + ChangedMs)
        m_changedAt.reset();

    if (view.skillListOpen && m_state != ListState::Open)
        OpenTheList(now, !seen);
    if (closes)
        CloseTheList(now, chosen);
    if (m_state == ListState::Open)
    {
        DealTheList(view, places);
        Mark(view, places, now);
    }
    if (m_state == ListState::Closing && now - m_listAt >= m_closeWait + FallWaitMs + FallMs)
        m_state = ListState::Closed;

    SkillMotion motion;
    PutTheChange(motion, now);
    if (m_state != ListState::Closed)
        PutTheList(motion, now);
    return motion;
}

void SkillWatch::Change(const BarSkill& skill, std::uint32_t now, std::uint32_t wait)
{
    m_before = *m_skill;
    m_side = skill.slot < m_skill->slot ? -1 : 1;
    m_changedAt = now;
    m_changeWait = wait;
}

void SkillWatch::OpenTheList(std::uint32_t now, bool settled)
{
    const bool closing = m_state == ListState::Closing;
    m_riseFrom = settled ? 1.0f : (closing ? RiseAt(now) : 0.0f);
    m_spreadFrom = settled ? 1.0f : (closing ? SpreadAt(now) : 0.0f);
    m_state = ListState::Open;
    m_listAt = now;
    m_mark.reset();
}

void SkillWatch::CloseTheList(std::uint32_t now, bool chosen)
{
    m_riseFrom = RiseAt(now);
    m_spreadFrom = SpreadAt(now);
    m_state = ListState::Closing;
    m_listAt = now;
    m_closeWait = chosen ? ChosenWaitMs : 0;
    m_chosen = chosen;
    if (!chosen)
        m_pointed = -1;
    ChooseIn(m_list, m_skill->slot);
    ChooseIn(m_orders, m_skill->slot);
}

void SkillWatch::DealTheList(const BarView& view, std::span<const SkillPlace> places)
{
    m_list = CardsOf(view.skillList, places, m_list);
    m_orders = CardsOf(view.ravenOrders, places, m_orders);
    const auto pointed = std::ranges::find_if(places, &SkillPlace::pointed);
    m_pointed = pointed == places.end() ? -1 : pointed->slot;
    m_chosen = false;
}

void SkillWatch::Mark(const BarView& view, std::span<const SkillPlace> places, std::uint32_t now)
{
    const SkillPlace* place = PlaceOf(places, m_pointed >= 0 ? m_pointed : view.skill.slot);
    if (place == nullptr)
    {
        m_mark.reset();
        return;
    }
    const Corner corner{place->left, place->top};
    // The same one, though its list moved, does not slide.
    if (!m_mark || m_markSlot == place->slot)
    {
        if (m_mark)
        {
            m_markFrom.left += corner.left - m_mark->left;
            m_markFrom.top += corner.top - m_mark->top;
        }
        else
        {
            m_markFrom = corner;
        }
    }
    else
    {
        m_markFrom = MarkAt(now);
        m_markAt = now;
    }
    m_mark = corner;
    m_markSlot = place->slot;
}

float SkillWatch::RiseAt(std::uint32_t now) const
{
    if (m_state == ListState::Open)
        return m_riseFrom + (1.0f - m_riseFrom) * SlowingDown(ProgressAt(m_listAt, RiseMs, now));
    const float fall = ProgressAt(m_listAt, FallMs, now, m_closeWait + FallWaitMs);
    return m_riseFrom * (1.0f - fall * fall);
}

float SkillWatch::SpreadAt(std::uint32_t now) const
{
    if (m_state == ListState::Open)
        return m_spreadFrom + (1.0f - m_spreadFrom) * SpreadOf(ProgressAt(m_listAt, SpreadMs, now, SpreadWaitMs));
    return m_spreadFrom * (1.0f - SoftAtBothEnds(ProgressAt(m_listAt, GatherMs, now, m_closeWait)));
}

SkillWatch::Corner SkillWatch::MarkAt(std::uint32_t now) const
{
    const float progress = SoftAtBothEnds(ProgressAt(m_markAt, MarkMs, now));
    return {.left = m_markFrom.left + (m_mark->left - m_markFrom.left) * progress,
            .top = m_markFrom.top + (m_mark->top - m_markFrom.top) * progress};
}

void SkillWatch::PutTheChange(SkillMotion& motion, std::uint32_t now) const
{
    if (!m_changedAt)
        return;
    const std::uint32_t gone = now - *m_changedAt;
    motion.side = m_side;
    motion.changeSeconds = gone < m_changeWait ? 0.0f : static_cast<float>(gone - m_changeWait) / 1000.0f;
    const float progress = ProgressAt(*m_changedAt, BeltMs, now, m_changeWait);
    if (progress >= 1.0f)
        return;
    motion.before = m_before;
    motion.belt = BeltAt(progress);
}

void SkillWatch::PutTheList(SkillMotion& motion, std::uint32_t now) const
{
    motion.listShown = true;
    motion.list = m_list;
    motion.orders = m_orders;
    motion.rise = RiseAt(now);
    motion.spread = SpreadAt(now);
    motion.pointed = m_pointed;
    motion.chosen = m_chosen;
    if (!m_mark)
        return;
    const Corner corner = MarkAt(now);
    motion.markShown = true;
    motion.markLeft = corner.left;
    motion.markTop = corner.top;
}
} // namespace Client::Hud
