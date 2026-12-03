#ifndef MIKROBASE_ACCOUNTINGHANDLER_H
#define MIKROBASE_ACCOUNTINGHANDLER_H

#include <memory>
#include <string>

#include "EZRadiusClientIdentify.h"
#include "RadiusContext.h"
#include "RadiusPacket.h"
#include "SessionTerminator.h"

namespace mikrobase {

// Answers Accounting-Request (Start / Interim-Update / Stop) and keeps the online list and the stored usage current.
// The router gets its Accounting-Response at once; the work behind it is asynchronous.
// Every Interim-Update and Stop stores the bytes since the previous one in the session row and subtracts them from
// the user's remaining download / upload. Reactor thread only.
class AccountingHandler
{
public:
    AccountingHandler(RadiusContext &context, SessionTerminator &terminator) : m_context(context), m_terminator(terminator) {}

    void Handle(RadiusPacket &request, EZRadiusClientIdentify &from, const std::shared_ptr<const Router> &router);

    // Puts a session that is already stored as active back into the online list (after a restart).
    void Restore(const SessionRecord &record);

private:
    struct Report;

    void Create(const std::shared_ptr<Report> &report);
    void Update(OnlineSession &session, const Report &report);
    void Stop(const Report &report);
    void Charge(OnlineSession &session, int64_t downloadDelta, int64_t uploadDelta);

    RadiusContext &m_context;
    SessionTerminator &m_terminator;
};

} // namespace mikrobase

#endif // MIKROBASE_ACCOUNTINGHANDLER_H
