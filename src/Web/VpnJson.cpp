#include "VpnJson.h"

#include <cstdio>

#include "Core/BinaryText.h"

namespace mikrobase {

JsonValue VpnJson::SettingsClient(const VpnSettings &settings)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("dns", settings.dns);
    json.Set("refreshIntervalSeconds", static_cast<int64_t>(settings.refreshMinutes) * 60);
    return json;
}

JsonValue VpnJson::SettingsPanel(const VpnSettings &settings)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("dns", settings.dns);
    json.Set("refreshMinutes", settings.refreshMinutes);
    json.Set("updatedAt", settings.updatedAt);
    return json;
}

static JsonValue Protocols(const VpnConfig &config)
{
    JsonValue list = JsonValue::MakeArray();
    for (const std::string &p : config.protocols)
        list.Push(p);
    return list;
}

// The names a seller can write in the header: [crlf] becomes a CR LF pair, [host] the Host / SNI name of the config (the
// host of the server when none is set). Case does not matter. The panel keeps and shows the header as it was typed.
std::string VpnJson::ExpandHeader(const VpnConfig &config)
{
    const std::string &name = config.sni.empty() ? config.host : config.sni;
    auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    auto matches = [&](const std::string &text, size_t pos, const char *word) {
        for (size_t i = 0; word[i]; ++i)
            if (pos + i >= text.size() || lower(text[pos + i]) != word[i])
                return false;
        return true;
    };
    std::string out;
    const std::string &in = config.header;
    for (size_t i = 0; i < in.size();) {
        if (in[i] == '[' && matches(in, i, "[crlf]")) {
            out += "\r\n";
            i += 6;
        } else if (in[i] == '[' && matches(in, i, "[host]")) {
            out += name;
            i += 6;
        } else {
            out += in[i++];
        }
    }
    return out;
}

JsonValue VpnJson::ConfigClient(const VpnConfig &config)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", config.id);
    json.Set("name", config.name);
    json.Set("host", config.host);
    json.Set("port", config.port);
    json.Set("country", config.country);
    json.Set("protocols", Protocols(config));
    json.Set("sni", config.sni);
    json.Set("header", BinaryText::ToBase64(ExpandHeader(config)));
    json.Set("udpOverTcp", config.udpOverTcp);
    json.Set("minTunnels", config.minTunnels);
    json.Set("maxTunnels", config.maxTunnels);
    return json;
}

JsonValue VpnJson::ConfigPanel(const VpnConfig &config)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", config.id);
    json.Set("name", config.name);
    json.Set("host", config.host);
    json.Set("port", config.port);
    json.Set("country", config.country);
    json.Set("protocols", Protocols(config));
    json.Set("sni", config.sni);
    json.Set("headerBase64", BinaryText::ToBase64(config.header));
    json.Set("headerHex", BinaryText::ToHex(config.header));
    json.Set("headerText", BinaryText::Escape(config.header));
    json.Set("headerSize", static_cast<int64_t>(config.header.size()));
    json.Set("udpOverTcp", config.udpOverTcp);
    json.Set("minTunnels", config.minTunnels);
    json.Set("maxTunnels", config.maxTunnels);
    json.Set("sortOrder", config.sortOrder);
    json.Set("enable", config.enable);
    json.Set("createdAt", config.createdAt);
    json.Set("updatedAt", config.updatedAt);
    return json;
}

JsonValue VpnJson::NoticeClient(const VpnNotice &notice)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", notice.id);
    json.Set("title", notice.title);
    json.Set("body", notice.body);
    json.Set("format", "markdown");
    json.Set("direction", notice.direction);
    json.Set("maxViews", notice.maxViews);
    json.Set("endsAt", notice.endsAt);
    return json;
}

JsonValue VpnJson::NoticePanel(const VpnNotice &notice, int64_t viewers)
{
    JsonValue json = JsonValue::MakeObject();
    json.Set("id", notice.id);
    json.Set("title", notice.title);
    json.Set("body", notice.body);
    json.Set("direction", notice.direction);
    json.Set("maxViews", notice.maxViews);
    json.Set("enable", notice.enable);
    json.Set("startsAt", notice.startsAt);
    json.Set("endsAt", notice.endsAt);
    json.Set("createdAt", notice.createdAt);
    json.Set("updatedAt", notice.updatedAt);
    json.Set("viewers", viewers);
    return json;
}

std::string VpnJson::ETag(const JsonValue &content)
{
    const std::string text = content.Dump();
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "v1-%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

} // namespace mikrobase
