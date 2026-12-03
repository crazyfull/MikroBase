#ifndef MIKROBASE_SESSIONCONTROLLER_H
#define MIKROBASE_SESSIONCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// Sessions of the signed-in owner's users.
//   GET  /api/sessions/online?limit=&offset=   {total, items}   who is online now
//   GET  /api/sessions?limit=&offset=                           newest sessions, online or ended
//   POST /api/sessions/:id/disconnect                           Disconnect-Request to the router
class SessionController
{
public:
    explicit SessionController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_SESSIONCONTROLLER_H
