#ifndef MIKROBASE_OWNER_H
#define MIKROBASE_OWNER_H

#include <cstdint>
#include <string>

namespace mikrobase {

// A seller / administrator of the panel. Exactly one owner is the main owner: only it creates and deletes owners.
struct Owner
{
    int64_t id = 0;
    std::string username;
    std::string passwordHash;        // PasswordHasher format, never the clear text
    std::string name;
    bool enable = true;
    bool isMain = false;
    bool defaultPassword = false;    // still the password set by the installer: the panel suggests changing it
    int64_t createdAt = 0;           // unix seconds

    // Expired users (no active / unused profile) are deleted this many days after their last profile ended; 0 = never.
    int64_t cleanDays = 0;
};

// One address of an owner's panel or user portal (normalized, see SiteTable): host "" = any host, path "" = the root.
// An owner may have several addresses (a domain can change, the old ones keep working). No address at all = the owner
// uses the default panel / portal of the server.
struct OwnerSite
{
    int64_t id = 0;
    int64_t ownerId = 0;
    std::string kind;       // "panel" or "portal"
    std::string host;
    std::string path;
};

} // namespace mikrobase

#endif // MIKROBASE_OWNER_H
