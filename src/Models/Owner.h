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
};

} // namespace mikrobase

#endif // MIKROBASE_OWNER_H
