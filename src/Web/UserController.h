#ifndef MIKROBASE_USERCONTROLLER_H
#define MIKROBASE_USERCONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// The customers (users) of the signed-in owner: accounts, their profiles, their sessions.
//   GET    /api/users?search=&limit=&offset=   {total, items}
//   POST   /api/users                          {username, password, sharedUsers?, enable?, comment?, profileId?}
//   GET    /api/users/:id                      user + profiles (with what is left) + online count
//   PUT    /api/users/:id                      any of username, password, sharedUsers, enable, comment
//   DELETE /api/users/:id
//   POST   /api/users/:id/profiles             {profileId}      gives the user a profile
//   DELETE /api/users/:id/profiles/:upId                        takes it away
//   GET    /api/users/:id/sessions?limit=
//   POST   /api/users/:id/disconnect                            ends every online session of the user
// Disabling or deleting a user also disconnects it and ends its portal sign-ins.
class UserController
{
public:
    explicit UserController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    void Create(const std::shared_ptr<ApiCall> &call);
    void Get(const std::shared_ptr<ApiCall> &call);
    void Update(const std::shared_ptr<ApiCall> &call);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_USERCONTROLLER_H
