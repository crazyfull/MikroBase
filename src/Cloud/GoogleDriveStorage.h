#ifndef MIKROBASE_GOOGLEDRIVESTORAGE_H
#define MIKROBASE_GOOGLEDRIVESTORAGE_H

#include <ctime>
#include <memory>

#include "CloudStorage.h"

namespace rizweb { class HTTPFetcher; struct HTTPFetchRequest; struct HTTPFetchResponse; }

namespace mikrobase {

struct GoogleDriveSettings
{
    std::string clientId;
    std::string clientSecret;
    std::string refreshToken;
    // Changeable for tests (a local fake server) and proxies.
    std::string apiBase = "https://www.googleapis.com";
    std::string tokenUrl = "https://oauth2.googleapis.com/token";
    std::string deviceUrl = "https://oauth2.googleapis.com/device/code";
    std::string rootFolder = "Mikrobase";   // the fixed top folder
};

// "Connect to Google" without copying a token by hand: the OAuth device flow (client type "TVs and Limited Input devices",
// scope drive.file). The person opens a Google page, types a short code and agrees; then the poll returns a refresh token.
struct GoogleDeviceAuth
{
    std::string deviceCode;
    std::string userCode;
    std::string verificationUrl;
    int intervalSeconds = 5;
    int expiresInSeconds = 1800;
};

struct GoogleDevicePoll
{
    enum Status { Pending, Done, Denied, Expired, Failed } status = Pending;
    std::string refreshToken;
    std::string error;
};

class GoogleAuth
{
public:
    static bool Start(const GoogleDriveSettings &settings, GoogleDeviceAuth &auth, std::string &error);
    static GoogleDevicePoll Poll(const GoogleDriveSettings &settings, const std::string &deviceCode);
};

// Google Drive v3 through the HTTPS client of RizWEB. OAuth 2 with a refresh token; scope drive.file is enough
// (MikroBase only sees the folders and files it created itself).
class GoogleDriveStorage : public CloudStorage
{
public:
    explicit GoogleDriveStorage(GoogleDriveSettings settings);
    ~GoogleDriveStorage() override;

    bool Quota(CloudQuota &quota, std::string &error) override;
    bool List(const std::string &folder, std::vector<CloudFile> &files, std::string &error) override;
    bool Upload(const std::string &folder, const std::string &localPath, const std::string &remoteName,
                const std::map<std::string, std::string> &properties, CloudFile &uploaded, std::string &error) override;
    bool Download(const std::string &fileId, const std::string &localPath, std::string &error) override;
    bool Delete(const std::string &fileId, std::string &error) override;

private:
    // One request, tried again a few times when the connection breaks or Google answers 429/5xx; errors name the step.
    rizweb::HTTPFetchResponse Fetch(const rizweb::HTTPFetchRequest &request, const char *step);
    bool EnsureToken(std::string &error);
    bool EnsureFolder(const std::string &name, const std::string &parentId, bool create, std::string &id, std::string &error);
    bool FolderPath(const std::string &folder, bool create, std::string &folderId, std::string &error);

    GoogleDriveSettings m_settings;
    std::unique_ptr<rizweb::HTTPFetcher> m_http;
    std::string m_accessToken;
    std::time_t m_tokenUntil = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_GOOGLEDRIVESTORAGE_H
