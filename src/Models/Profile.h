#ifndef MIKROBASE_PROFILE_H
#define MIKROBASE_PROFILE_H

#include <cstdint>
#include <string>

namespace mikrobase {

// When the validity of a profile starts counting.
enum class StartWith {
    Assigned,    // the moment the profile is given to the user
    FirstAuth    // the first successful authentication
};

const char *StartWithName(StartWith value);                     // "assigned" / "first-auth"
StartWith ParseStartWith(const std::string &text);              // unknown text -> Assigned

// A service plan an owner sells. All limits are part of the profile (there are no separate limitation tables).
struct Profile
{
    int64_t id = 0;
    int64_t ownerId = 0;
    std::string name;
    std::string nameForUsers;        // the name the customer sees
    int64_t validitySeconds = 0;     // wall-clock validity; 0 = never expires
    StartWith startWith = StartWith::FirstAuth;
    int64_t downloadLimit = 0;       // bytes in total; 0 = unlimited
    int64_t uploadLimit = 0;         // bytes in total; 0 = unlimited
    int64_t totalLimit = 0;          // download + upload together, bytes; 0 = unlimited
    std::string rateLimit;           // MikroTik "rx/tx" text such as "10M/20M"; empty = none
};

} // namespace mikrobase

#endif // MIKROBASE_PROFILE_H
