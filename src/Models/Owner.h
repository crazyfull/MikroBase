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

    // Addresses of this owner's panels (normalized, see SiteTable): host "" = any host, path "" = the root.
    // Both empty = the owner uses the default panel / portal of the server.
    std::string panelHost;
    std::string panelPath;
    std::string portalHost;
    std::string portalPath;

    // Expired users (no active / unused profile) are deleted this many days after their last profile ended; 0 = never.
    int64_t cleanDays = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_OWNER_H
