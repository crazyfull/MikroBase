#ifndef MIKROBASE_SITETABLE_H
#define MIKROBASE_SITETABLE_H

#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

#include "Models/Owner.h"

namespace mikrobase {

// Which panel answers a web request. One web port serves everything; the Host header and the first part of the
// URL path tell the panel and the owner:
//
//   owner A   panel  panel.a.com  /            portal  a.com  /my-account
//   owner B   panel  shop.com     /manage      portal  shop.com  /
//
// An owner that sets nothing is served by the defaults: the owner panel at "/" and the user portal at "/portal"
// of any host (a user of such an owner has to tell the name of the seller at sign-in).
// Entries are unique per (host, path); a host-specific entry beats "any host", a longer path beats a shorter one.
class SiteTable
{
public:
    enum class Kind { Panel, Portal };

    struct Match
    {
        Kind kind = Kind::Panel;
        int64_t ownerId = 0;        // 0 = default site (no owner fixed)
        std::string prefix;         // "" or "/path": the part of the URL that belongs to the site
    };

    // Lower-case host without port / trailing dot and a path like "/a/b" without trailing slash ("" = root).
    // The error is empty when the values are acceptable.
    static std::string NormalizeHost(const std::string &host, std::string &error);
    static std::string NormalizePath(const std::string &path, std::string &error);

    static constexpr const char *DefaultPortalPath = "/portal";

    // Replaces all entries with the addresses of these owners (enabled or not: a disabled owner cannot sign in anyway).
    void Rebuild(const std::vector<Owner> &owners);

    // Checks the four values for this owner against the entries of the other owners. Returns the error or "".
    std::string Check(int64_t ownerId, const std::string &panelHost, const std::string &panelPath,
                      const std::string &portalHost, const std::string &portalPath) const;

    // host: already lower case without port. urlPath starts with '/'.
    Match Resolve(const std::string &host, const std::string &urlPath) const;

private:
    struct Entry
    {
        Kind kind;
        std::string host;
        std::string path;
        int64_t ownerId;
    };
    static bool PathCovers(const std::string &prefix, const std::string &urlPath);

    mutable std::shared_mutex m_mutex;
    std::vector<Entry> m_entries;
};

} // namespace mikrobase

#endif // MIKROBASE_SITETABLE_H
