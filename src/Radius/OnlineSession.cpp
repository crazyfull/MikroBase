#include "OnlineSession.h"

namespace mikrobase {

static void Subtract(int64_t &remaining, int64_t used)
{
    if (remaining == UserProfile::Unlimited)
        return;
    remaining = remaining > used ? remaining - used : 0;
}

void OnlineSession::ApplyTotals(int64_t download, int64_t upload, int64_t &deltaDownload, int64_t &deltaUpload)
{
    deltaDownload = download >= downloadTotal ? download - downloadTotal : download;
    deltaUpload = upload >= uploadTotal ? upload - uploadTotal : upload;
    downloadTotal = download;
    uploadTotal = upload;
    if (userProfileId != 0) {
        Subtract(remainingDownload, deltaDownload);
        Subtract(remainingUpload, deltaUpload);
        Subtract(remainingTotal, deltaDownload + deltaUpload);
    }
}

bool OnlineSession::MustEnd(int64_t now, std::string &cause) const
{
    if (userProfileId == 0)
        return false;
    if (expiresAt > 0 && now >= expiresAt) {
        cause = "Session-Timeout";
        return true;
    }
    if (remainingDownload == 0) {
        cause = "Download-Limit";
        return true;
    }
    if (remainingUpload == 0) {
        cause = "Upload-Limit";
        return true;
    }
    if (remainingTotal == 0) {
        cause = "Total-Limit";
        return true;
    }
    return false;
}

std::string OnlineSession::Key() const
{
    return std::to_string(router ? router->id : 0) + "|" + acctSessionId;
}

} // namespace mikrobase
