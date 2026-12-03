#ifndef MIKROBASE_PROFILECONTROLLER_H
#define MIKROBASE_PROFILECONTROLLER_H

#include "ApiRouter.h"
#include "WebContext.h"

namespace mikrobase {

// The profiles (service plans) of the signed-in owner.
//   GET    /api/profiles
//   POST   /api/profiles       {name, nameForUsers?, validitySeconds?, startWith?, downloadLimit?, uploadLimit?, rateLimit?}
//   PUT    /api/profiles/:id   same fields, all optional (a change does not touch what users already have left)
//   DELETE /api/profiles/:id   409 while a user has the profile
class ProfileController
{
public:
    explicit ProfileController(WebContext &context) : m_context(context) {}
    void Register(ApiRouter &router);

private:
    // Fills the profile from the body; the values already in the profile are the defaults. false: answered with 400.
    static bool Read(const std::shared_ptr<ApiCall> &call, Profile &profile, bool creating);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_PROFILECONTROLLER_H
