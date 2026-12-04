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
    const int64_t ownerId = session.ownerId;

    m_context.userProfiles.SetStatus(finishedId, UserProfileStatus::Expired, [this, userId, finishedId, ownerId, cause](RepositoryResult<int64_t> &&) {
        m_context.userProfiles.ActivateNext(userId, [this, userId, finishedId, ownerId, cause](RepositoryResult<std::optional<UserProfile>> &&next) {
            m_context.Post([this, userId, finishedId, ownerId, cause, next] {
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
                (void)ownerId;
            });
        });
    });
}

} // namespace mikrobase
