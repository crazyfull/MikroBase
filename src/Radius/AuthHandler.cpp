#include "AuthHandler.h"

#include <ctime>
#include <optional>

#include "AccessPolicy.h"
#include "EZResponse.h"
#include "PasswordVerifier.h"

namespace mikrobase {

namespace {
constexpr uint32_t MikrotikVendorId = 14988;
constexpr unsigned char MikrotikRateLimit = 8;
constexpr int MaxProfileTries = 3;
constexpr const char *GenericFailure = "Authentication failed";
}

struct AuthHandler::Attempt
{
    Attempt(const RadiusPacket &packet, const EZRadiusClientIdentify &identify, std::shared_ptr<const Router> routerPointer)
        : request(packet), from(identify), router(std::move(routerPointer))
    {
    }

    RadiusPacket request;
    EZRadiusClientIdentify from;
    std::shared_ptr<const Router> router;
    std::string username;
    std::optional<User> user;
    std::optional<UserProfile> userProfile;
    std::optional<Profile> profile;
    PasswordVerifier::Result password;
    int tries = 0;
};

static int64_t Now() { return static_cast<int64_t>(std::time(nullptr)); }

void AuthHandler::Handle(RadiusPacket &request, EZRadiusClientIdentify &from, const std::shared_ptr<const Router> &router)
{
    auto attempt = std::make_shared<Attempt>(request, from, router);
    m_context.routerStats.Count(router->id, router->ownerId, RouterStatsRegistry::Counter::AuthRequest);
    attempt->username = request.getAttribute(USER_NAME).strValue;
    if (attempt->username.empty()) {
        m_context.routerStats.Count(router->id, router->ownerId, RouterStatsRegistry::Counter::BadRequest);
        Reject(*attempt, GenericFailure);
        return;
    }

    m_context.users.FindByUsername(router->ownerId, attempt->username, [this, attempt](RepositoryResult<std::optional<User>> &&found) {
        if (!found.ok || !found.value) {
            m_context.Post([this, attempt] { Finish(attempt); });
            return;
        }
        attempt->user = std::move(found.value);
        LoadProfile(attempt);
    });
}

void AuthHandler::LoadProfile(const std::shared_ptr<Attempt> &attempt)
{
    m_context.userProfiles.FindCurrent(attempt->user->id, Now(), [this, attempt](RepositoryResult<std::optional<UserProfile>> &&current) {
        if (!current.ok || !current.value) {
            m_context.Post([this, attempt] { Finish(attempt); });
            return;
        }
        attempt->userProfile = std::move(current.value);
        m_context.profiles.FindById(attempt->router->ownerId, attempt->userProfile->profileId,
                                    [this, attempt](RepositoryResult<std::optional<Profile>> &&found) {
                                        if (found.ok)
                                            attempt->profile = std::move(found.value);
                                        m_context.Post([this, attempt] { Finish(attempt); });
                                    });
    });
}

void AuthHandler::Finish(const std::shared_ptr<Attempt> &attempt)
{
    Attempt &a = *attempt;
    if (!a.user) {
        Reject(a, GenericFailure);
        return;
    }

    a.password = PasswordVerifier::Verify(a.request, a.user->password);
    if (!a.password.ok) {
        Reject(a, GenericFailure);
        return;
    }
    if (!a.user->enable) {
        Reject(a, "Account disabled");
        return;
    }
    if (!a.userProfile || !a.profile) {
        Reject(a, "No active profile");
        return;
    }

    const int64_t now = Now();
    const AccessDecision decision = AccessPolicy::Evaluate(*a.user, *a.userProfile, *a.profile, now);
    if (!decision.allowed) {
        if (decision.expiredByTime && ++a.tries < MaxProfileTries) {
            // the profile is over: mark it and look at the next waiting one
            m_context.userProfiles.SetStatus(a.userProfile->id, UserProfileStatus::Expired,
                                             [this, attempt](RepositoryResult<int64_t> &&) { LoadProfile(attempt); });
            return;
        }
        Reject(a, decision.reason);
        return;
    }

    int64_t expiresAt = decision.expiresAt;
    if (decision.startProfile) {
        m_context.userProfiles.Start(a.userProfile->id, a.profile->validitySeconds, [](RepositoryResult<int64_t> &&) {});
    }

    // shared_users: make room for this session by ending the oldest ones
    const int allowed = a.user->sharedUsers < 1 ? 1 : a.user->sharedUsers;
    std::vector<OnlineSession *> online = m_context.table.ByUser(a.user->id);
    if (static_cast<int>(online.size()) >= allowed) {
        const size_t surplus = online.size() - static_cast<size_t>(allowed) + 1;
        for (size_t i = 0; i < surplus && i < online.size(); ++i)
            m_terminator.Kill(*online[i], "Shared-Users-Replaced");
    }

    // With a profile waiting behind this one the router gets no Session-Timeout: when the time is over MikroBase
    // moves the user to the next profile and the session goes on.
    if (expiresAt == 0) {
        Accept(a, 0);
        return;
    }
    m_context.userProfiles.CountWaiting(a.user->id, a.userProfile->id, [this, attempt, expiresAt](RepositoryResult<int64_t> &&waiting) {
        const bool hasReserve = waiting.ok && waiting.value > 0;
        m_context.Post([this, attempt, expiresAt, hasReserve] { Accept(*attempt, hasReserve ? 0 : expiresAt); });
    });
}

void AuthHandler::Accept(Attempt &attempt, int64_t expiresAt)
{
    EZResponse response;
    response.AddAttribute(ACCT_INTERIM_INTERVAL, static_cast<uint32_t>(m_context.settings.interimSeconds));
    if (expiresAt > 0) {
        const int64_t left = expiresAt - Now();
        response.AddAttribute(SESSION_TIMEOUT, static_cast<uint32_t>(left > 1 ? left : 1));
    }
    if (!attempt.profile->rateLimit.empty())
        response.AddVendorAttribute(MikrotikVendorId, MikrotikRateLimit, attempt.profile->rateLimit.c_str());
    if (attempt.password.method == PasswordVerifier::Method::MsChapV2)
        response.AddMSCHAPv2Result(attempt.password.v2);
    response.Send(ACCESS_ACCEPT, &attempt.from);
    m_context.routerStats.Count(attempt.router->id, attempt.router->ownerId, RouterStatsRegistry::Counter::AuthAccept);
}

void AuthHandler::Reject(Attempt &attempt, const std::string &reason)
{
    EZResponse response;
    if (!reason.empty())
        response.AddAttribute(REPLY_MESSAGE, reason.c_str());
    if (attempt.password.method == PasswordVerifier::Method::MsChapV1 || attempt.password.method == PasswordVerifier::Method::MsChapV2)
        response.AddMSCHAPError(attempt.password.msIdent);
    response.Send(ACCESS_REJECT, &attempt.from);
    m_context.routerStats.Count(attempt.router->id, attempt.router->ownerId, RouterStatsRegistry::Counter::AuthReject);
}

} // namespace mikrobase
