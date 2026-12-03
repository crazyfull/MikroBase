#include "DisconnectService.h"

#include "clsEpollReactor.h"

namespace mikrobase {

DisconnectService::~DisconnectService()
{
    *m_alive = false;
    m_pending.clear();      // cancels the requests that are still running
}

bool DisconnectService::Disconnect(const OnlineSession &session, Done done)
{
    if (!session.router || session.nasIp.empty() || session.nasIp == Router::AnyAddress)
        return false;

    EZClientSettings settings;
    settings.Host = session.nasIp;
    settings.Secret = session.router->EffectiveCoaSecret();
    settings.CoAPort = session.router->coaPort;
    settings.TimeOut = 2000;
    settings.RetryCount = 2;

    auto client = std::make_unique<EZRadiusClient>(m_reactor, settings);
    client->AddAttribute(USER_NAME, session.username.c_str());
    client->AddAttribute(ACCT_SESSION_ID, session.acctSessionId.c_str());

    const uint64_t id = m_nextId++;
    EZRadiusClient *raw = client.get();
    std::shared_ptr<bool> alive = m_alive;
    const bool started = raw->Send(C_DISCONNECT_REQUEST, [this, id, alive, done](EZRadiusClient &finished, EZResult result) {
        const bool ok = result == EZResult::OK && finished.GetResponseType() == DISCONNECT_ACK;
        if (!*alive)
            return;
        // the client must not be destroyed inside its own callback
        m_reactor->post([this, id, alive] {
            if (*alive)
                m_pending.erase(id);
        });
        if (done)
            done(ok);
    });
    if (!started)
        return false;
    m_pending[id] = std::move(client);
    return true;
}

} // namespace mikrobase
