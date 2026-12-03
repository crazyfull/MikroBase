#ifndef MIKROBASE_ROUTER_H
#define MIKROBASE_ROUTER_H

#include <cstdint>
#include <string>

namespace mikrobase {

// A MikroTik router (RADIUS client) of one owner. Its address is unique: the source IP of a RADIUS packet
// finds the router and so the owner. The address "0.0.0.0" matches every IP that has no router of its own.
struct Router
{
    static constexpr const char *AnyAddress = "0.0.0.0";

    int64_t id = 0;
    int64_t ownerId = 0;
    std::string name;
    std::string address;
    std::string secret;              // shared secret of Access and Accounting packets
    int coaPort = 3799;              // where MikroBase sends Disconnect / CoA requests
    std::string coaSecret;           // empty = the same as secret
    bool enable = true;

    const std::string &EffectiveCoaSecret() const { return coaSecret.empty() ? secret : coaSecret; }
};

} // namespace mikrobase

#endif // MIKROBASE_ROUTER_H
