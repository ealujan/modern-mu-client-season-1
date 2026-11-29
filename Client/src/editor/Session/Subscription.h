#pragma once

#include "Document/Command.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace Client::Session
{
namespace Detail
{
enum class EventKind : std::uint8_t
{
    Document,
    World,
    Selection,
    Saved,
};
} // namespace Detail

using EventKind = Detail::EventKind;

struct Event
{
    EventKind kind = EventKind::Document;
    Document::DocumentChange change{};
};

class EditorSession;

class Subscription
{
public:
    Subscription() = default;
    ~Subscription();
    Subscription(Subscription&& other) noexcept;
    Subscription& operator=(Subscription&& other) noexcept;
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;

    void Reset() noexcept;

private:
    friend class EditorSession;
    class Listeners;

    Subscription(const std::shared_ptr<Listeners>& listeners, std::size_t id);

    static std::shared_ptr<Listeners> MakeListeners();
    static Subscription Connect(const std::shared_ptr<Listeners>& listeners,
                                std::function<void(const Event&)> callback);
    static void Notify(std::shared_ptr<Listeners> listeners, std::vector<Event> events);

    std::weak_ptr<Listeners> m_listeners;
    std::size_t m_id = 0;
};
} // namespace Client::Session
