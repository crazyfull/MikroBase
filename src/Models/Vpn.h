#ifndef MIKROBASE_VPN_H
#define MIKROBASE_VPN_H

#include <cstdint>
#include <string>
#include <vector>

namespace mikrobase {

// What the VPN app (arspand) receives from one member (owner): its general settings, its server entries and its notices.
// All of it belongs to the owner; the app reaches it with the credentials of one of the owner's users.

struct VpnSettings
{
    int64_t ownerId = 0;
    std::string dns;                  // IPv4 / IPv6 address of the DNS server for the tunnel, empty = the app decides
    int refreshMinutes = 30;          // how often the app asks again (a hint for the app)
    int reconnectDelaySeconds = 15;   // the app waits this long after its user was disconnected from the server
    int64_t updatedAt = 0;
};

struct VpnConfig
{
    int64_t id = 0;
    int64_t ownerId = 0;
    std::string name;
    std::string host;                 // domain name, IPv4 or IPv6 address
    int port = 443;
    std::string country;              // ISO 3166-1 alpha-2 in capitals ("DE"), empty = none: the app shows the flag of it
    std::string protocol = "tcp";   // "tcp" or "tls" (stored in the column `protocols`; an old row with a list keeps its first one)
    std::string sni;                  // server name for TLS, empty = the app uses the host
    std::string header;               // the first bytes the app sends after connecting (the handshake): raw bytes, may be binary
    bool udpOverTcp = false;
    int minTunnels = 1;
    int maxTunnels = 4;
    int sortOrder = 0;
    bool enable = true;
    int64_t createdAt = 0;
    int64_t updatedAt = 0;
};

struct VpnNotice
{
    int64_t id = 0;
    int64_t ownerId = 0;
    std::string title;
    std::string body;                 // Markdown subset, see docs/VPN_APP_API.md
    std::string direction = "auto";   // "auto", "rtl" or "ltr"
    int maxViews = 0;                 // how many times ONE user sees it, 0 = every time (until it is switched off)
    bool enable = true;
    int64_t startsAt = 0;             // 0 = from now on
    int64_t endsAt = 0;               // 0 = no end
    int64_t createdAt = 0;
    int64_t updatedAt = 0;
};

} // namespace mikrobase

#endif // MIKROBASE_VPN_H
