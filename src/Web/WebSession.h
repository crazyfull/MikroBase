#ifndef MIKROBASE_WEBSESSION_H
#define MIKROBASE_WEBSESSION_H

#include <cstdint>
#include <string>

namespace mikrobase {

// Who is signed in to a panel.
struct WebSession
{
    enum class Kind { Owner, User };

    Kind kind = Kind::Owner;
    int64_t ownerId = 0;        // the owner (for a user: the owner the user belongs to)
    int64_t userId = 0;         // Kind::User only
    bool isMain = false;        // Kind::Owner only: the main owner
    std::string username;
    int64_t expiresAt = 0;      // unix seconds, moves forward while the session is used
};

} // namespace mikrobase

#endif // MIKROBASE_WEBSESSION_H
