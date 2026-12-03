#ifndef MIKROBASE_AUTHHANDLER_H
#define MIKROBASE_AUTHHANDLER_H

#include <memory>
#include <string>

#include "EZRadiusClientIdentify.h"
#include "RadiusContext.h"
#include "RadiusPacket.h"
#include "SessionTerminator.h"

namespace mikrobase {

// Answers Access-Request. The user is looked up inside the owner of the router (so the same username may exist for
// several owners). A user that is online and signs in again with all its shared_users slots used is ACCEPTED and its
// oldest session is disconnected (MikroTik User Manager would reject the new one).
// Reactor thread; the database part runs on workers and returns through RadiusContext::Post().
class AuthHandler
{
public:
    AuthHandler(RadiusContext &context, SessionTerminator &terminator) : m_context(context), m_terminator(terminator) {}

    void Handle(RadiusPacket &request, EZRadiusClientIdentify &from, const std::shared_ptr<const Router> &router);

private:
    struct Attempt;

    void LoadProfile(const std::shared_ptr<Attempt> &attempt);
    void Finish(const std::shared_ptr<Attempt> &attempt);
    void Accept(Attempt &attempt, int64_t expiresAt);
    void Reject(Attempt &attempt, const std::string &reason);

    RadiusContext &m_context;
    SessionTerminator &m_terminator;
};

} // namespace mikrobase

#endif // MIKROBASE_AUTHHANDLER_H
