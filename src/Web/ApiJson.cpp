#include "ApiJson.h"

namespace mikrobase {

JsonValue ApiJson::FromOwner(const Owner &owner)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", owner.id);
    json.Set("username", owner.username);
    json.Set("name", owner.name);
    json.Set("enable", owner.enable);
    json.Set("isMain", owner.isMain);
    json.Set("defaultPassword", owner.defaultPassword);
    json.Set("createdAt", owner.createdAt);
    json.Set("panelHost", owner.panelHost);
    json.Set("panelPath", owner.panelPath);
    json.Set("portalHost", owner.portalHost);
    json.Set("portalPath", owner.portalPath);
    json.Set("cleanDays", owner.cleanDays);
    return json;
}

JsonValue ApiJson::SitesOf(const Owner &owner)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("panelHost", owner.panelHost);
    json.Set("panelPath", owner.panelPath);
    json.Set("portalHost", owner.portalHost);
    json.Set("portalPath", owner.portalPath);
    return json;
}

// MikroTik Rate-Limit is "rx/tx": rx is what the customer uploads, tx what the customer downloads.
void ApiJson::SetRates(JsonValue &json, const std::string &rateLimit)
{
    std::string upload, download;
    const size_t slash = rateLimit.find('/');
    upload = rateLimit.substr(0, slash);
    if (slash != std::string::npos) {
        download = rateLimit.substr(slash + 1);
        const size_t space = download.find(' ');       // extra parts (burst) are not split
        if (space != std::string::npos)
            download.resize(space);
    }
    json.Set("rateUpload", upload == "0" ? std::string() : upload);
    json.Set("rateDownload", download == "0" ? std::string() : download);
}

JsonValue ApiJson::FromTraffic(const TrafficPeriod &period, int64_t now)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", period.id);
    json.Set("start", period.periodStart);
    json.Set("end", period.periodEnd);
    json.Set("download", period.downloadBytes);
    json.Set("upload", period.uploadBytes);
    json.Set("current", period.periodStart <= now && now < period.periodEnd);
    return json;
}

JsonValue ApiJson::FromUser(const User &user)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", user.id);
    json.Set("username", user.username);
    json.Set("password", user.password);
    json.Set("sharedUsers", user.sharedUsers);
    json.Set("enable", user.enable);
    json.Set("description", user.description);
    json.Set("phone", user.phone);
    json.Set("email", user.email);
    json.Set("telegram", user.telegram);
    json.Set("totalDownload", user.totalDownload);
    json.Set("totalUpload", user.totalUpload);
    json.Set("totalUptime", user.totalUptime);
    json.Set("createdAt", user.createdAt);
    return json;
}

JsonValue ApiJson::FromRouter(const Router &router)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", router.id);
    json.Set("name", router.name);
    json.Set("address", router.address);
    json.Set("secret", router.secret);
    json.Set("coaPort", router.coaPort);
    json.Set("coaSecret", router.coaSecret);
    json.Set("enable", router.enable);
    return json;
}

JsonValue ApiJson::FromProfile(const Profile &profile)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", profile.id);
    json.Set("name", profile.name);
    json.Set("nameForUsers", profile.nameForUsers);
    json.Set("validitySeconds", profile.validitySeconds);
    json.Set("startWith", StartWithName(profile.startWith));
    json.Set("downloadLimit", profile.downloadLimit);
    json.Set("uploadLimit", profile.uploadLimit);
    json.Set("totalLimit", profile.totalLimit);
    json.Set("rateLimit", profile.rateLimit);
    SetRates(json, profile.rateLimit);
    return json;
}

JsonValue ApiJson::FromSession(const SessionRecord &session)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", session.id);
    json.Set("userId", session.userId);
    json.Set("routerId", session.routerId);
    json.Set("username", session.username);
    json.Set("framedIp", session.framedIp);
    json.Set("callingStationId", session.callingStationId);
    json.Set("startedAt", session.startedAt);
    json.Set("lastUpdate", session.lastUpdate);
    json.Set("endedAt", session.endedAt);
    json.Set("downloadBytes", session.downloadBytes);
    json.Set("uploadBytes", session.uploadBytes);
    json.Set("terminateCause", session.terminateCause);
    json.Set("active", session.active);
    return json;
}

JsonValue ApiJson::FromUserProfile(const UserProfileDetail &detail, int64_t now)
{
    const UserProfile &up = detail.userProfile;
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", up.id);
    json.Set("profileId", up.profileId);
    json.Set("name", detail.profileName);
    json.Set("nameForUsers", detail.nameForUsers);
    json.Set("status", UserProfileStatusName(up.status));
    json.Set("assignedAt", up.assignedAt);
    json.Set("startedAt", up.startedAt);
    json.Set("expiresAt", up.expiresAt);
    json.Set("endedAt", up.endedAt);
    int64_t remaining = up.RemainingSeconds(now);
    if (up.status == UserProfileStatus::Waiting)
        remaining = detail.validitySeconds > 0 ? detail.validitySeconds : -1;
    else if (up.status == UserProfileStatus::Expired) {
        // what was left at the moment it expired (0 when the time ran out, -1 when time was never limited)
        if (up.expiresAt <= 0)
            remaining = -1;
        else
            remaining = up.endedAt > 0 && up.expiresAt > up.endedAt ? up.expiresAt - up.endedAt : 0;
    }
    json.Set("remainingSeconds", remaining);
    json.Set("downloadRemaining", up.downloadRemaining);
    json.Set("uploadRemaining", up.uploadRemaining);
    json.Set("totalRemaining", up.totalRemaining);
    json.Set("validitySeconds", detail.validitySeconds);
    json.Set("downloadLimit", detail.downloadLimit);
    json.Set("uploadLimit", detail.uploadLimit);
    json.Set("totalLimit", detail.totalLimit);
    json.Set("rateLimit", detail.rateLimit);
    SetRates(json, detail.rateLimit);
    return json;
}

} // namespace mikrobase
