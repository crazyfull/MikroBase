#include "UserAuthenticator.h"

#include "ApiErrors.h"

namespace mikrobase {

namespace {
bool SamePassword(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
}

bool UserAuthenticator::AnswerFailure(const std::shared_ptr<ApiCall> &call, Outcome outcome, const std::string &error, bool withCodes)
{
    auto fail = [&](int status, const char *message, const char *code) {
        if (withCodes)
            call->Fail(status, message, code);
        else
            call->Fail(status, message);
    };
    switch (outcome) {
    case Outcome::Ok:
        return false;
    case Outcome::Wrong:
        fail(401, "Wrong username or password", "invalid_credentials");
        return true;
    case Outcome::NeedSeller:
        fail(409, "Several sellers have this username: enter the name of your seller", "seller_required");
        return true;
    case Outcome::Blocked:
        fail(429, "Too many failed attempts, try again in a few minutes", "too_many_attempts");
        return true;
    case Outcome::Error:
        ApiErrors::FromRepository(call, error);
        return true;
    }
    return true;
}

void UserAuthenticator::Authenticate(const std::shared_ptr<ApiCall> &call, const std::string &username, const std::string &password,
                                     const std::string &seller, Done done)
{
    const std::string key = LoginThrottle::MakeKey(call->clientIp, username);
    if (m_context.userLogins.IsBlocked(key)) {
        done(Outcome::Blocked, User(), std::string());
        return;
    }

    if (call->siteOwnerId != 0) {
        // the address of one owner: only its own users can sign in here
        m_context.users.FindByUsername(call->siteOwnerId, username, [this, call, key, password, done](RepositoryResult<std::optional<User>> &&found) {
            if (!found.ok) {
                done(Outcome::Error, User(), found.error);
                return;
            }
            if (!found.value || !SamePassword(found.value->password, password)) {
                m_context.userLogins.Failure(key);
                done(Outcome::Wrong, User(), std::string());
                return;
            }
            CheckOwner(call, *found.value, key, done);
        });
        return;
    }

    m_context.users.FindAllByUsername(username, [this, call, key, password, seller, done](RepositoryResult<std::vector<User>> &&found) {
        if (!found.ok) {
            done(Outcome::Error, User(), found.error);
            return;
        }
        auto matches = std::make_shared<std::vector<User>>();
        for (const User &user : found.value) {
            if (SamePassword(user.password, password))
                matches->push_back(user);
        }
        if (matches->empty()) {
            m_context.userLogins.Failure(key);
            done(Outcome::Wrong, User(), std::string());
            return;
        }
        if (matches->size() == 1) {
            CheckOwner(call, matches->front(), key, done);
            return;
        }
        if (seller.empty()) {
            done(Outcome::NeedSeller, User(), std::string());
            return;
        }
        m_context.owners.FindByUsername(seller, [this, call, key, matches, done](RepositoryResult<std::optional<Owner>> &&owner) {
            if (owner.ok && owner.value) {
                for (const User &user : *matches) {
                    if (user.ownerId == owner.value->id) {
                        CheckOwner(call, user, key, done);
                        return;
                    }
                }
            }
            m_context.userLogins.Failure(key);
            done(Outcome::Wrong, User(), std::string());
        });
    });
}

void UserAuthenticator::CheckOwner(const std::shared_ptr<ApiCall> &, const User &user, const std::string &key, Done done)
{
    m_context.owners.FindById(user.ownerId, [this, user, key, done](RepositoryResult<std::optional<Owner>> &&owner) {
        if (!owner.ok) {
            done(Outcome::Error, User(), owner.error);
            return;
        }
        if (!owner.value || !owner.value->enable) {
            m_context.userLogins.Failure(key);
            done(Outcome::Wrong, User(), std::string());
            return;
        }
        m_context.userLogins.Success(key);
        done(Outcome::Ok, user, std::string());
    });
}

void UserAuthenticator::SetPassword(WebContext &context, const User &user, const std::string &fresh, const std::string &keepToken,
                                    std::function<void(RepositoryResult<int64_t> &&)> done)
{
    WebContext *ctx = &context;
    const int64_t userId = user.id;
    context.users.ChangePassword(user.ownerId, userId, fresh, [ctx, userId, keepToken, done](RepositoryResult<int64_t> &&result) {
        if (result.ok)
            ctx->userTokens.RemoveUser(userId, keepToken);
        done(std::move(result));
    });
}

} // namespace mikrobase
