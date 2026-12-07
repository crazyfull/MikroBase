#ifndef MIKROBASE_CLOUDSTORAGE_H
#define MIKROBASE_CLOUDSTORAGE_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mikrobase {

// One backup file in the cloud.
struct CloudFile
{
    std::string id;
    std::string name;
    int64_t size = 0;
    int64_t createdAt = 0;
    std::string scope;          // "full" | "owner"
    int64_t ownerId = 0;
    std::string ownerName;
    std::string createdBy;
};

struct CloudQuota
{
    int64_t used = 0;
    int64_t limit = 0;          // 0 = unlimited
};

// Where the backups go. All calls block (worker thread only) and fill `error` when they fail.
// `folder` is the name X of the sub folder: the files live in Mikrobase/X.
class CloudStorage
{
public:
    virtual ~CloudStorage() = default;
    virtual bool Quota(CloudQuota &quota, std::string &error) = 0;
    // Newest first.
    virtual bool List(const std::string &folder, std::vector<CloudFile> &files, std::string &error) = 0;
    virtual bool Upload(const std::string &folder, const std::string &localPath, const std::string &remoteName,
                        const std::map<std::string, std::string> &properties, CloudFile &uploaded, std::string &error) = 0;
    virtual bool Download(const std::string &fileId, const std::string &localPath, std::string &error) = 0;
    virtual bool Delete(const std::string &fileId, std::string &error) = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_CLOUDSTORAGE_H
