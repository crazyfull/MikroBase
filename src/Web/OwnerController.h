#ifndef MIKROBASE_OWNERCONTROLLER_H
#define MIKROBASE_OWNERCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// Owners (sellers). Only the main owner creates, changes and deletes owners.
//   GET    /api/owners
//   POST   /api/owners                {username, password, name}
//   PUT    /api/owners/:id            {name, enable}
//   POST   /api/owners/:id/password   {newPassword}
//   DELETE /api/owners/:id
//   GET/PUT /api/me/sites, /api/owners/:id/sites   {sites: [{kind: panel|portal, host, path}]}  (the old four fields still work)
class OwnerController
{
public:
    explicit OwnerController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    void GetSites(const std::shared_ptr<ApiCall> &call, int64_t ownerId);
    void PutSites(const std::shared_ptr<ApiCall> &call, int64_t ownerId);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_OWNERCONTROLLER_H
