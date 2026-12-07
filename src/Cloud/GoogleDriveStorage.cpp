#include "GoogleDriveStorage.h"

#include <chrono>
#include <cstdio>
#include <thread>
#include <fstream>
#include <sstream>

#include "Json/JsonParser.h"
#include "Json/JsonValue.h"
#include "Client/clsHTTPFetcher.h"

namespace mikrobase {

namespace {

std::string UrlEncode(const std::string &text)
{
    static const char *hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out += static_cast<char>(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// a value inside '...' of a Drive query
std::string QueryQuote(const std::string &text)
{
    std::string out;
    for (char c : text) {
        if (c == '\\' || c == '\'')
            out += '\\';
        out += c;
    }
    return out;
}

std::string DriveError(const rizweb::HTTPFetchResponse &response)
{
    if (!response.error.empty())
        return response.error;
    JsonValue json;
    std::string ignored;
    if (JsonParser::Parse(response.body, json, ignored)) {
        const std::string &message = json.Get("error").Get("message").AsString();
        if (!message.empty())
            return "Google: " + message;
        const std::string &description = json.Get("error_description").AsString();
        if (!description.empty())
            return "Google: " + description;
    }
    return "Google answered HTTP " + std::to_string(response.status);
}

bool ParseBody(const rizweb::HTTPFetchResponse &response, JsonValue &json, std::string &error)
{
    if (!response.ok()) {
        error = DriveError(response);
        return false;
    }
    std::string why;
    if (!JsonParser::Parse(response.body, json, why)) {
        error = "unexpected answer of Google: " + why;
        return false;
    }
    return true;
}

// 2026-12-07T08:15:30.123Z
int64_t ParseTime(const std::string &text)
{
    std::tm tm{};
    if (std::sscanf(text.c_str(), "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
        return 0;
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    return static_cast<int64_t>(timegm(&tm));
}

CloudFile ToFile(const JsonValue &item)
{
    CloudFile file;
    file.id = item.Get("id").AsString();
    file.name = item.Get("name").AsString();
    file.size = std::strtoll(item.Get("size").AsString().c_str(), nullptr, 10);
    file.createdAt = ParseTime(item.Get("createdTime").AsString());
    const JsonValue &props = item.Get("appProperties");
    file.scope = props.Get("scope").AsString();
    file.ownerId = std::strtoll(props.Get("ownerId").AsString().c_str(), nullptr, 10);
    file.ownerName = props.Get("ownerName").AsString();
    file.createdBy = props.Get("createdBy").AsString();
    return file;
}

} // namespace

namespace {
const char *kScope = "https://www.googleapis.com/auth/drive.file";
}

bool GoogleAuth::Start(const GoogleDriveSettings &settings, GoogleDeviceAuth &auth, std::string &error)
{
    if (settings.clientId.empty() || settings.clientSecret.empty()) {
        error = "Save the client id and the client secret first";
        return false;
    }
    rizweb::HTTPFetcher http;
    rizweb::HTTPFetchRequest request;
    request.method = "POST";
    request.url = settings.deviceUrl;
    request.body = "client_id=" + UrlEncode(settings.clientId) + "&scope=" + UrlEncode(kScope);
    request.timeoutSeconds = 30;
    request.header("Content-Type", "application/x-www-form-urlencoded");
    rizweb::HTTPFetchResponse response = http.fetch(request);
    JsonValue json;
    std::string why;
    if (!response.ok() || !JsonParser::Parse(response.body, json, why)) {
        error = response.ok() ? "unexpected answer of Google" : DriveError(response);
        if (response.status == 401 || response.status == 400)
            error += " (the OAuth client must be of the type \"TVs and Limited Input devices\")";
        return false;
    }
    auth.deviceCode = json.Get("device_code").AsString();
    auth.userCode = json.Get("user_code").AsString();
    auth.verificationUrl = json.Get("verification_url").AsString();
    auth.intervalSeconds = json.Get("interval").AsInt(5);
    auth.expiresInSeconds = json.Get("expires_in").AsInt(1800);
    if (auth.deviceCode.empty() || auth.userCode.empty()) {
        error = "Google did not give a code";
        return false;
    }
    return true;
}

GoogleDevicePoll GoogleAuth::Poll(const GoogleDriveSettings &settings, const std::string &deviceCode)
{
    GoogleDevicePoll poll;
    rizweb::HTTPFetcher http;
    rizweb::HTTPFetchRequest request;
    request.method = "POST";
    request.url = settings.tokenUrl;
    request.body = "client_id=" + UrlEncode(settings.clientId) + "&client_secret=" + UrlEncode(settings.clientSecret) +
                   "&device_code=" + UrlEncode(deviceCode) + "&grant_type=" + UrlEncode("urn:ietf:params:oauth:grant-type:device_code");
    request.timeoutSeconds = 30;
    request.header("Content-Type", "application/x-www-form-urlencoded");
    rizweb::HTTPFetchResponse response = http.fetch(request);
    JsonValue json;
    std::string why;
    if (response.status == 0 || !JsonParser::Parse(response.body, json, why)) {
        poll.status = GoogleDevicePoll::Failed;
        poll.error = response.error.empty() ? "unexpected answer of Google" : response.error;
        return poll;
    }
    const std::string &code = json.Get("error").AsString();
    if (code.empty() && !json.Get("refresh_token").AsString().empty()) {
        poll.status = GoogleDevicePoll::Done;
        poll.refreshToken = json.Get("refresh_token").AsString();
    } else if (code == "authorization_pending" || code == "slow_down") {
        poll.status = GoogleDevicePoll::Pending;
    } else if (code == "access_denied") {
        poll.status = GoogleDevicePoll::Denied;
    } else if (code == "expired_token") {
        poll.status = GoogleDevicePoll::Expired;
    } else {
        poll.status = GoogleDevicePoll::Failed;
        poll.error = DriveError(response);
    }
    return poll;
}

GoogleDriveStorage::GoogleDriveStorage(GoogleDriveSettings settings)
    : m_settings(std::move(settings)), m_http(std::make_unique<rizweb::HTTPFetcher>())
{
}

GoogleDriveStorage::~GoogleDriveStorage() = default;

rizweb::HTTPFetchResponse GoogleDriveStorage::Fetch(const rizweb::HTTPFetchRequest &request, const char *step)
{
    rizweb::HTTPFetchResponse response;
    for (int attempt = 1; attempt <= 3; ++attempt) {
        response = m_http->fetch(request);
        const bool transient = (!response.error.empty() && !response.ok() && response.status < 400) ||
                               response.status == 429 || response.status >= 500;
        if (!transient || attempt == 3)
            break;
        std::this_thread::sleep_for(std::chrono::seconds(attempt));
    }
    if (!response.error.empty())
        response.error = std::string(step) + ": " + response.error + (response.status ? " (HTTP " + std::to_string(response.status) + ")" : "");
    return response;
}

bool GoogleDriveStorage::EnsureToken(std::string &error)
{
    if (!m_accessToken.empty() && std::time(nullptr) < m_tokenUntil - 60)
        return true;
    if (m_settings.clientId.empty() || m_settings.clientSecret.empty() || m_settings.refreshToken.empty()) {
        error = "Google Drive is not set up (client id, client secret and refresh token are needed)";
        return false;
    }
    const std::string body = "client_id=" + UrlEncode(m_settings.clientId) + "&client_secret=" + UrlEncode(m_settings.clientSecret) +
                             "&refresh_token=" + UrlEncode(m_settings.refreshToken) + "&grant_type=refresh_token";
    rizweb::HTTPFetchRequest tokenRequest;
    tokenRequest.method = "POST";
    tokenRequest.url = m_settings.tokenUrl;
    tokenRequest.body = body;
    tokenRequest.header("Content-Type", "application/x-www-form-urlencoded");
    rizweb::HTTPFetchResponse response = Fetch(tokenRequest, "sign in to Google");
    JsonValue json;
    if (!ParseBody(response, json, error)) {
        if (response.body.find("invalid_grant") != std::string::npos)
            error = "Google access expired or was revoked (" + error + "). Connect again in Cloud > Settings.";
        return false;
    }
    m_accessToken = json.Get("access_token").AsString();
    if (m_accessToken.empty()) {
        error = "Google did not give an access token";
        return false;
    }
    m_tokenUntil = std::time(nullptr) + json.Get("expires_in").AsInt(3600);
    return true;
}

bool GoogleDriveStorage::EnsureFolder(const std::string &name, const std::string &parentId, bool create, std::string &id, std::string &error)
{
    if (!EnsureToken(error))
        return false;
    const std::string query = "name = '" + QueryQuote(name) + "' and mimeType = 'application/vnd.google-apps.folder' and trashed = false and '" +
                              QueryQuote(parentId) + "' in parents";
    rizweb::HTTPFetchRequest find;
    find.url = m_settings.apiBase + "/drive/v3/files?q=" + UrlEncode(query) + "&fields=" + UrlEncode("files(id,name)") + "&pageSize=10";
    find.header("Authorization", "Bearer " + m_accessToken);
    JsonValue json;
    if (!ParseBody(Fetch(find, "find folder"), json, error))
        return false;
    if (json.Get("files").Size() > 0) {
        id = json.Get("files").At(0).Get("id").AsString();
        return true;
    }
    if (!create) {
        id.clear();
        return true;
    }
    JsonValue meta = JsonValue::MakeObject();
    meta.Set("name", name);
    meta.Set("mimeType", "application/vnd.google-apps.folder");
    JsonValue parents = JsonValue::MakeArray();
    parents.Push(parentId);
    meta.Set("parents", std::move(parents));
    rizweb::HTTPFetchRequest make;
    make.method = "POST";
    make.url = m_settings.apiBase + "/drive/v3/files?fields=id";
    make.body = meta.Dump();
    make.header("Authorization", "Bearer " + m_accessToken).header("Content-Type", "application/json");
    JsonValue created;
    if (!ParseBody(Fetch(make, "create folder"), created, error))
        return false;
    id = created.Get("id").AsString();
    return !id.empty();
}

// Mikrobase/<folder>
bool GoogleDriveStorage::FolderPath(const std::string &folder, bool create, std::string &folderId, std::string &error)
{
    std::string rootId;
    if (!EnsureFolder(m_settings.rootFolder, "root", create, rootId, error))
        return false;
    if (rootId.empty()) {
        folderId.clear();
        return true;
    }
    return EnsureFolder(folder, rootId, create, folderId, error);
}

bool GoogleDriveStorage::Quota(CloudQuota &quota, std::string &error)
{
    if (!EnsureToken(error))
        return false;
    rizweb::HTTPFetchRequest request;
    request.url = m_settings.apiBase + "/drive/v3/about?fields=storageQuota";
    request.header("Authorization", "Bearer " + m_accessToken);
    JsonValue json;
    if (!ParseBody(Fetch(request, "read quota"), json, error))
        return false;
    const JsonValue &q = json.Get("storageQuota");
    quota.used = std::strtoll(q.Get("usage").AsString().c_str(), nullptr, 10);
    quota.limit = std::strtoll(q.Get("limit").AsString().c_str(), nullptr, 10);
    return true;
}

bool GoogleDriveStorage::List(const std::string &folder, std::vector<CloudFile> &files, std::string &error)
{
    files.clear();
    std::string folderId;
    if (!FolderPath(folder, false, folderId, error))
        return false;
    if (folderId.empty())
        return true;                        // nothing was ever saved
    std::string pageToken;
    do {
        rizweb::HTTPFetchRequest request;
        request.url = m_settings.apiBase + "/drive/v3/files?q=" +
                      UrlEncode("'" + QueryQuote(folderId) + "' in parents and trashed = false and mimeType != 'application/vnd.google-apps.folder'") +
                      "&fields=" + UrlEncode("nextPageToken,files(id,name,size,createdTime,appProperties)") +
                      "&orderBy=createdTime%20desc&pageSize=200" + (pageToken.empty() ? "" : "&pageToken=" + UrlEncode(pageToken));
        request.header("Authorization", "Bearer " + m_accessToken);
        JsonValue json;
        if (!ParseBody(Fetch(request, "list backups"), json, error))
            return false;
        for (size_t i = 0; i < json.Get("files").Size(); ++i)
            files.push_back(ToFile(json.Get("files").At(i)));
        pageToken = json.Get("nextPageToken").AsString();
    } while (!pageToken.empty() && files.size() < 5000);
    return true;
}

bool GoogleDriveStorage::Upload(const std::string &folder, const std::string &localPath, const std::string &remoteName,
                                const std::map<std::string, std::string> &properties, CloudFile &uploaded, std::string &error)
{
    std::string folderId;
    if (!FolderPath(folder, true, folderId, error))
        return false;
    std::ifstream in(localPath, std::ios::binary);
    if (!in) {
        error = "cannot read the backup file";
        return false;
    }
    std::ostringstream content;
    content << in.rdbuf();
    const std::string data = content.str();

    JsonValue meta = JsonValue::MakeObject();
    meta.Set("name", remoteName);
    JsonValue parents = JsonValue::MakeArray();
    parents.Push(folderId);
    meta.Set("parents", std::move(parents));
    JsonValue props = JsonValue::MakeObject();
    for (const auto &entry : properties)
        props.Set(entry.first, entry.second);
    meta.Set("appProperties", std::move(props));

    // 1. start a resumable upload, 2. send the bytes in one request. A broken connection starts over; before that the
    // folder is looked at, because Google may have kept the file although the answer never arrived.
    std::string lastError;
    for (int attempt = 1; attempt <= 3; ++attempt) {
        if (attempt > 1) {
            std::this_thread::sleep_for(std::chrono::seconds(2 * attempt));
            std::vector<CloudFile> existing;
            std::string ignored;
            if (List(folder, existing, ignored))
                for (const CloudFile &file : existing)
                    if (file.name == remoteName && file.size == static_cast<int64_t>(data.size())) {
                        uploaded = file;
                        return true;
                    }
            if (!EnsureToken(ignored))
                break;
        }
        rizweb::HTTPFetchRequest start;
        start.method = "POST";
        start.url = m_settings.apiBase + "/upload/drive/v3/files?uploadType=resumable&fields=" + UrlEncode("id,name,size,createdTime,appProperties");
        start.body = meta.Dump();
        start.timeoutSeconds = 60;
        start.header("Authorization", "Bearer " + m_accessToken)
            .header("Content-Type", "application/json; charset=UTF-8")
            .header("X-Upload-Content-Type", "application/octet-stream")
            .header("X-Upload-Content-Length", std::to_string(data.size()));
        rizweb::HTTPFetchResponse started = Fetch(start, "start upload");
        const std::string *location = started.header("Location");
        // only the Location header matters here, even if the (empty) body did not arrive completely
        if (started.status != 200 || !location || location->empty()) {
            lastError = started.ok() ? "Google did not give an upload address" : DriveError(started);
            if (started.status >= 400 && started.status < 500)
                break;
            continue;
        }
        rizweb::HTTPFetchRequest put;
        put.method = "PUT";
        put.url = *location;
        put.body = data;
        put.timeoutSeconds = 600;
        put.header("Content-Type", "application/octet-stream");
        rizweb::HTTPFetchResponse sent = m_http->fetch(put);
        JsonValue json;
        std::string why;
        if (sent.ok() && ParseBody(sent, json, why)) {
            uploaded = ToFile(json);
            if (!uploaded.id.empty())
                return true;
            why = "Google did not name the new file";
        }
        lastError = "upload: " + (sent.ok() ? why : DriveError(sent)) + (sent.status ? " (HTTP " + std::to_string(sent.status) + ")" : "");
        if (sent.status >= 400 && sent.status < 500)
            break;
    }
    error = lastError.empty() ? "upload failed" : lastError;
    return false;
}

bool GoogleDriveStorage::Download(const std::string &fileId, const std::string &localPath, std::string &error)
{
    if (!EnsureToken(error))
        return false;
    std::remove(localPath.c_str());
    rizweb::HTTPFetchRequest request;
    request.url = m_settings.apiBase + "/drive/v3/files/" + UrlEncode(fileId) + "?alt=media";
    request.downloadPath = localPath;
    request.timeoutSeconds = 600;
    request.maxResponseBytes = 0;
    request.header("Authorization", "Bearer " + m_accessToken);
    rizweb::HTTPFetchResponse response = Fetch(request, "download");
    if (!response.ok()) {
        std::remove(localPath.c_str());
        error = DriveError(response);
        return false;
    }
    return true;
}

bool GoogleDriveStorage::Delete(const std::string &fileId, std::string &error)
{
    if (!EnsureToken(error))
        return false;
    rizweb::HTTPFetchRequest request;
    request.method = "DELETE";
    request.url = m_settings.apiBase + "/drive/v3/files/" + UrlEncode(fileId);
    request.header("Authorization", "Bearer " + m_accessToken);
    rizweb::HTTPFetchResponse response = Fetch(request, "delete");
    if (!response.ok() && response.status != 404) {
        error = DriveError(response);
        return false;
    }
    return true;
}

} // namespace mikrobase
