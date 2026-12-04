#ifndef MIKROBASE_RADIUSSETTINGS_H
#define MIKROBASE_RADIUSSETTINGS_H

#include <cstdint>
#include <string>

namespace mikrobase {

// Values the RADIUS part needs from the settings table and its defaults.
struct RadiusSettings
{
    uint16_t authPort = 1812;
    uint16_t acctPort = 1813;
    std::string bindAddress = "0.0.0.0";
    int interimSeconds = 60;             // Acct-Interim-Interval given to routers: how often usage is stored
    int monitorSeconds = 10;             // how often the online sessions are checked for expiry
    int killedKeepSeconds = 300;         // how long MikroBase waits for the Stop of a session it disconnected
    int maxSessionsPerUser = 100;        // the newest ended sessions kept per user (a ring); online ones are never removed
    int64_t sessionKeepSeconds = 0;      // ended sessions older than this are deleted; 0 = keep them
};

} // namespace mikrobase

#endif // MIKROBASE_RADIUSSETTINGS_H
