#include "SiteTable.h"

#include <cctype>

namespace mikrobase {

namespace {
std::string Trim(const std::string &text)
{
    size_t begin = 0, end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])))
        ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return text.substr(begin, end - begin);
}
}

std::string SiteTable::NormalizeHost(const std::string &host, std::string &error)
{
    std::string text = Trim(host);
    for (char &c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    while (!text.empty() && text.back() == '.')
        text.pop_back();
    if (text.size() > 253) {
        error = "The domain is too long";
        return std::string();
    }
    for (char c : text) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-')) {
            error = "The domain may only contain letters, digits, '.' and '-' (no port, no http://)";
            return std::string();
        }
    }
    if (!text.empty() && (text[0] == '.' || text[0] == '-' || text.find("..") != std::string::npos)) {
        error = "The domain is not valid";
        return std::string();
    }
    return text;
}

std::string SiteTable::NormalizePath(const std::string &path, std::string &error)
{
    std::string text = Trim(path);
    while (text.size() > 1 && text.back() == '/')
        text.pop_back();
    if (text.empty() || text == "/")
        return std::string();
    if (text[0] != '/') {
        error = "The path must start with '/'";
        return std::string();
    }
    if (text.size() > 100) {
        error = "The path is too long";
        return std::string();
    }
    bool segmentStart = true;
    for (size_t i = 1; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '/') {
            if (segmentStart) {
                error = "The path has an empty part";
                return std::string();
            }
            segmentStart = true;
            continue;
        }
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '~')) {
            error = "The path may only contain letters, digits, '-', '_', '.', '~' and '/'";
            return std::string();
        }
        if (segmentStart && c == '.' && (text.compare(i, 2, "..") == 0 || i + 1 == text.size() || text[i + 1] == '/')) {
            error = "The path is not valid";
            return std::string();
        }
        segmentStart = false;
    }
    return text;
}

void SiteTable::Rebuild(const std::vector<Owner> &owners)
{
    std::vector<Entry> entries;
    for (const Owner &owner : owners) {
        if (!owner.panelHost.empty() || !owner.panelPath.empty())
            entries.push_back({Kind::Panel, owner.panelHost, owner.panelPath, owner.id});
        if (!owner.portalHost.empty() || !owner.portalPath.empty())
            entries.push_back({Kind::Portal, owner.portalHost, owner.portalPath, owner.id});
    }
    std::unique_lock<std::shared_mutex> lock(m_mutex);
    m_entries.swap(entries);
}

std::string SiteTable::Check(int64_t ownerId, const std::string &panelHost, const std::string &panelPath,
                             const std::string &portalHost, const std::string &portalPath) const
{
    struct Wanted { const std::string *host; const std::string *path; const char *name; };
    const Wanted wanted[2] = {{&panelHost, &panelPath, "owner panel"}, {&portalHost, &portalPath, "user portal"}};

    for (const Wanted &w : wanted) {
        if (w.host->empty() && w.path->empty())
            continue;
        // any host + root / "/portal" belong to the default panels
        if (w.host->empty() && (w.path->empty() || *w.path == DefaultPortalPath))
            return std::string("The ") + w.name + " needs a domain or a path other than the defaults ('/' and '/portal' on any domain)";
    }
    if (*wanted[0].host == *wanted[1].host && *wanted[0].path == *wanted[1].path &&
        !(wanted[0].host->empty() && wanted[0].path->empty()))
        return "The owner panel and the user portal cannot have the same address";

    std::shared_lock<std::shared_mutex> lock(m_mutex);
    for (const Wanted &w : wanted) {
        if (w.host->empty() && w.path->empty())
            continue;
        for (const Entry &entry : m_entries) {
            if (entry.ownerId != ownerId && entry.host == *w.host && entry.path == *w.path)
                return std::string("This address of the ") + w.name + " is already used by another owner";
        }
    }
    return std::string();
}

bool SiteTable::PathCovers(const std::string &prefix, const std::string &urlPath)
{
    if (prefix.empty())
        return true;
    if (urlPath.compare(0, prefix.size(), prefix) != 0)
        return false;
    return urlPath.size() == prefix.size() || urlPath[prefix.size()] == '/';
}

SiteTable::Match SiteTable::Resolve(const std::string &host, const std::string &urlPath) const
{
    const Entry *best = nullptr;
    {
        std::shared_lock<std::shared_mutex> lock(m_mutex);
        for (const Entry &entry : m_entries) {
            if ((!entry.host.empty() && entry.host != host) || !PathCovers(entry.path, urlPath))
                continue;
            const bool better = !best || (!entry.host.empty() && best->host.empty()) ||
                                ((entry.host.empty() == best->host.empty()) && entry.path.size() > best->path.size());
            if (better) {
                // copy out of the lock below; entries are small
                best = &entry;
            }
        }
        if (best) {
            Match match;
            match.kind = best->kind;
            match.ownerId = best->ownerId;
            match.prefix = best->path;
            return match;
        }
    }
    Match match;
    if (PathCovers(DefaultPortalPath, urlPath)) {
        match.kind = Kind::Portal;
        match.prefix = DefaultPortalPath;
    }
    return match;
}

} // namespace mikrobase
