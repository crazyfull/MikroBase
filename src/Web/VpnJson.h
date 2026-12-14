#ifndef MIKROBASE_VPNJSON_H
#define MIKROBASE_VPNJSON_H

#include <string>
#include <vector>

#include "Json/JsonValue.h"
#include "Models/Vpn.h"

namespace mikrobase {

// The JSON of the VPN data. "client" = what the VPN app receives (the same fields for every user of an owner, so the
// answer can be compared with an ETag); "panel" = what the owner's page needs to edit it.
class VpnJson
{
public:
    static JsonValue SettingsClient(const VpnSettings &settings);
    static JsonValue SettingsPanel(const VpnSettings &settings);
    // The header bytes as the app must send them: [crlf] and [host] replaced (see the .cpp).
    static std::string ExpandHeader(const VpnConfig &config);
    static JsonValue ConfigClient(const VpnConfig &config);
    static JsonValue ConfigPanel(const VpnConfig &config);
    static JsonValue NoticeClient(const VpnNotice &notice);
    static JsonValue NoticePanel(const VpnNotice &notice, int64_t viewers);

    // A short fixed-length text of the content (FNV-1a 64 bit of its JSON): changes whenever the content does.
    static std::string ETag(const JsonValue &content);
};

} // namespace mikrobase

#endif // MIKROBASE_VPNJSON_H
