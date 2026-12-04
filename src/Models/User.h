#ifndef MIKROBASE_USER_H
#define MIKROBASE_USER_H

#include <cstdint>
#include <string>

namespace mikrobase {

// A RADIUS user (an internet customer) of one owner. The username is unique per owner.
struct User
{
    int64_t id = 0;
    int64_t ownerId = 0;
    std::string username;
    std::string password;            // clear text: RADIUS needs it for CHAP and MS-CHAP
    int sharedUsers = 1;             // simultaneous sessions allowed
    bool enable = true;
    std::string description;
    std::string phone;
    std::string email;
    std::string telegram;
    int64_t totalDownload = 0;       // bytes, all time
    int64_t totalUpload = 0;
    int64_t totalUptime = 0;         // seconds online, all time
    int64_t createdAt = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_USER_H
