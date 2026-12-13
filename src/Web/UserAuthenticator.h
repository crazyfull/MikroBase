#ifndef MIKROBASE_USERAUTHENTICATOR_H
#define MIKROBASE_USERAUTHENTICATOR_H

#include <functional>
#include <memory>
#include <string>

#include "ApiCall.h"
#include "Models/User.h"
#include "WebContext.h"

namespace mikrobase {

// Finds the end user a username and password belong to (the portal sign-in and the VPN app use the same rules):
//  - on the address of one owner only its users are looked at; on the default address every owner's users are,
//  - usernames are unique per seller only: with several matches the caller must tell the seller (outcome NeedSeller),
//  - the users of a disabled owner never sign in,
//  - wrong tries are counted per client address and username (LoginThrottle), too many are blocked for a while.
class UserAuthenticator
{
public:
    enum class Outcome
    {
        Ok,
        Wrong,          // unknown user or wrong password (or the owner is disabled)
        NeedSeller,
        Blocked,        // too many wrong tries
        Error           // the database failed: `error` has the text
    };

    typedef std::function<void(Outcome outcome, const User &user, const std::string &error)> Done;

    explicit UserAuthenticator(WebContext &context) : m_context(context) {}

    void Authenticate(const std::shared_ptr<ApiCall> &call, const std::string &username, const std::string &password,
                      const std::string &seller, Done done);

    // Answers the call for every outcome except Ok. True when it did (the caller stops).
    static bool AnswerFailure(const std::shared_ptr<ApiCall> &call, Outcome outcome, const std::string &error, bool withCodes = false);

private:
    void CheckOwner(const std::shared_ptr<ApiCall> &call, const User &user, const std::string &key, Done done);

    WebContext &m_context;
};

} // namespace mikrobase

#endif // MIKROBASE_USERAUTHENTICATOR_H
