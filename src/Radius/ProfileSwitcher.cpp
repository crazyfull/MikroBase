#include "ProfileSwitcher.h"

#include <ctime>

namespace mikrobase {

void ProfileSwitcher::Finished(OnlineSession &session, const std::string &cause)
{
    if (session.switching)
        return;
    session.switching = true;

    const int64_t userId = session.userId;
    const int64_t finishedId = session.userProfileId;

    m_context.userProfiles.SetStatus(finishedId, UserProfileStatus::Expired, [this, userId, finishedId, cause](RepositoryResult<int64_t> &&) {
        Continue(userId, finishedId, cause);
    });
}

void ProfileSwitcher::Removed(int64_t userId, int64_t removedId, const std::string &cause)
{
    m_context.Post([this, userId, removedId, cause] {
        bool online = false;
        for (OnlineSession *session : m_context.table.ByUser(userId))
            online = online || session->userProfileId == removedId;
        if (online)
            Continue(userId, removedId, cause);
    });
}

// The profile `finishedId` of the user is gone (expired or removed): start the next one for the sessions that used it,
// or end those sessions when there is none.
void ProfileSwitcher::Continue(int64_t userId, int64_t finishedId, const std::string &cause)
{
    m_context.userProfiles.ActivateNext(userId, [this, userId, finishedId, cause](RepositoryResult<std::optional<UserProfile>> &&next) {
        m_context.Post([this, userId, finishedId, cause, next] {
            std::optional<UserProfile> current;
            if (next.ok)
                current = next.value;
            std::vector<std::pair<int64_t, std::string>> toKill;
            for (OnlineSession *session : m_context.table.ByUser(userId)) {
                if (session->userProfileId != finishedId)
                    continue;           // already moved by another session of the user
                session->switching = false;
                if (current) {
                    session->userProfileId = current->id;
                    session->remainingDownload = current->downloadRemaining;
                    session->remainingUpload = current->uploadRemaining;
                    session->remainingTotal = current->totalRemaining;
                    session->expiresAt = current->expiresAt;
                } else {
                    toKill.emplace_back(session->router ? session->router->id : 0, session->acctSessionId);
                }
            }
            for (const auto &key : toKill)
                m_terminator.Kill(key.first, key.second, cause);
        });
    });
}

} // namespace mikrobase
