#pragma once

// What the F3 03 reply tells the session: state 0x3d (0x4c4854), in its place in the native order. The session
// implements it with Session::ServerSession::PublishWorldEntry and the tests record it.
namespace Client::Session
{
class IWorldEntryPublisher
{
public:
    virtual ~IWorldEntryPublisher() = default;
    virtual void PublishWorldEntry() = 0;
};
} // namespace Client::Session
