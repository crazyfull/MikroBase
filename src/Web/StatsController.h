#ifndef MIKROBASE_STATSCONTROLLER_H
#define MIKROBASE_STATSCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// GET /api/stats  ->  {users, online, routers, profiles} of the signed-in owner (for the panel's first page)
class StatsController
{
public:
    explicit StatsController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_STATSCONTROLLER_H
