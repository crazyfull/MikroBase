#ifndef MIKROBASE_DISCONNECTSERVICE_H
#define MIKROBASE_DISCONNECTSERVICE_H

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>

#include "EZRadiusClient.h"
#include "OnlineSession.h"

namespace netrector { class EpollReactor; }

namespace mikrobase {

// Sends Disconnect-Request (RFC 5176) to the router of a session, to its CoA port with its CoA secret.
// Reactor thread only; every request is asynchronous.
class DisconnectService
{
public:
    // ok = the router answered Disconnect-ACK
    typedef std::function<void(bool ok)> Done;

    explicit DisconnectService(netrector::EpollReactor *reactor) : m_reactor(reactor) {}
    ~DisconnectService();
    DisconnectService(const DisconnectService &) = delete;
    DisconnectService &operator=(const DisconnectService &) = delete;

    // false: the request could not even be started (no router address known); done is not called then.
    bool Disconnect(const OnlineSession &session, Done done = nullptr);

    size_t Pending() const { return m_pending.size(); }

private:
    netrector::EpollReactor *m_reactor;
    std::unordered_map<uint64_t, std::unique_ptr<EZRadiusClient>> m_pending;
    uint64_t m_nextId = 1;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
};

} // namespace mikrobase

#endif // MIKROBASE_DISCONNECTSERVICE_H
