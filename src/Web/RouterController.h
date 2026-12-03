#ifndef MIKROBASE_ROUTERCONTROLLER_H
#define MIKROBASE_ROUTERCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// The routers (RADIUS clients) of the signed-in owner. Every change refreshes the RADIUS server's router list.
//   GET    /api/routers
//   POST   /api/routers       {name, address, secret, coaPort?, coaSecret?, enable?}
//   PUT    /api/routers/:id   same fields, all optional
//   DELETE /api/routers/:id
// address is an IPv4 address; 0.0.0.0 means "any address that has no router of its own" (a warning is part of the answer).
class RouterController
{
public:
    explicit RouterController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    static bool ValidAddress(const std::string &address);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTERCONTROLLER_H
