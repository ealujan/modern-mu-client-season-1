#include "Session/Subscription.h"

#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace Client::Session
{
class Subscription::Listeners
{
public:
    [[nodiscard]] std::size_t Add(std::function<void(const Event&)> callback);
    void Remove(std::size_t id);
    void Notify(std::vector<Event> events);

private:
    void Dispatch(const Event& event);

    std::size_t m_nextId = 0;
    std::map<std::size_t, std::shared_ptr<std::function<void(const Event&)>>> m_callbacks;
    std::deque<Event> m_pending;
    bool m_notifying = false;
};

std::size_t Subscription::Listeners::Add(std::function<void(const Event&)> callback)
{
    const std::size_t id = m_nextId++;
    m_callbacks.emplace(id, std::make_shared<std::function<void(const Event&)>>(std::move(callback)));
    return id;
}

void Subscription::Listeners::Remove(std::size_t id)
{
    m_callbacks.extract(id);
}

void Subscription::Listeners::Dispatch(const Event& event)
{
    const std::size_t end = m_nextId;
    auto next = m_callbacks.begin();
    while (next != m_callbacks.end() && next->first < end)
    {
        const std::size_t id = next->first;
        {
            const auto callback = next->second;
            (*callback)(event);
        }
        next = m_callbacks.upper_bound(id);
    }
}

void Subscription::Listeners::Notify(std::vector<Event> events)
{
    for (Event& event : events)
    {
        m_pending.push_back(std::move(event));
    }
    if (m_notifying)
    {
        return;
    }

    m_notifying = true;
    try
    {
        while (!m_pending.empty())
        {
            Event event = std::move(m_pending.front());
            m_pending.pop_front();
            Dispatch(event);
        }
    }
    catch (...)
    {
        m_pending.clear();
        m_notifying = false;
        throw;
    }
    m_notifying = false;
}

Subscription::Subscription(const std::shared_ptr<Listeners>& listeners, std::size_t id)
    : m_listeners(listeners), m_id(id)
{
}

Subscription::~Subscription()
{
    Reset();
}

Subscription::Subscription(Subscription&& other) noexcept : m_listeners(std::move(other.m_listeners)), m_id(other.m_id)
{
}

Subscription& Subscription::operator=(Subscription&& other) noexcept
{
    if (this != &other)
    {
        Reset();
        m_listeners = std::move(other.m_listeners);
        m_id = other.m_id;
    }
    return *this;
}

void Subscription::Reset() noexcept
{
    if (const auto listeners = std::exchange(m_listeners, {}).lock())
    {
        listeners->Remove(m_id);
    }
}

std::shared_ptr<Subscription::Listeners> Subscription::MakeListeners()
{
    return std::make_shared<Listeners>();
}

Subscription Subscription::Connect(const std::shared_ptr<Listeners>& listeners,
                                   std::function<void(const Event&)> callback)
{
    return Subscription(listeners, listeners->Add(std::move(callback)));
}

void Subscription::Notify(std::shared_ptr<Listeners> listeners, std::vector<Event> events)
{
    listeners->Notify(std::move(events));
}
} // namespace Client::Session
