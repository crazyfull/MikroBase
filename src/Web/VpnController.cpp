#include "VpnController.h"

#include <arpa/inet.h>

#include <algorithm>
#include <cctype>
#include <ctime>

#include "ApiErrors.h"
#include "Core/BinaryText.h"
#include "InputReader.h"
#include "VpnJson.h"

namespace mikrobase {

namespace {

constexpr size_t kMaxHeaderBytes = 4096;
constexpr size_t kMaxNoticeBody = 16 * 1024;

bool IsIpAddress(const std::string &text)
{
    unsigned char buffer[sizeof(in6_addr)];
    return inet_pton(AF_INET, text.c_str(), buffer) == 1 || inet_pton(AF_INET6, text.c_str(), buffer) == 1;
}

// A domain name or an IPv4 / IPv6 address (letters, digits, '-', '.', ':' only: no spaces, no scheme, no path).
bool IsHost(const std::string &text)
{
    if (text.empty() || text.size() > 253)
        return false;
    if (IsIpAddress(text))
        return true;
    for (unsigned char c : text) {
        if (!std::isalnum(c) && c != '-' && c != '.' && c != '_')
            return false;
    }
    return text.front() != '.' && text.front() != '-' && text.back() != '-' && text.find("..") == std::string::npos;
}

} // namespace

bool VpnController::ReadSettings(const std::shared_ptr<ApiCall> &call, VpnSettings &settings)
{
    InputReader in(call->body);
    settings.dns = in.OptionalString("dns", settings.dns, 64);
    settings.refreshMinutes = static_cast<int>(in.OptionalInt("refreshMinutes", settings.refreshMinutes, 5, 1440));
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return false;
    }
    if (!settings.dns.empty() && !IsIpAddress(settings.dns)) {
        call->Fail(400, "'dns' must be an IPv4 or IPv6 address (or empty)");
        return false;
    }
    return true;
}

bool VpnController::ReadConfig(const std::shared_ptr<ApiCall> &call, VpnConfig &c, bool creating)
{
    InputReader in(call->body);
    if (creating || in.Has("name"))
        c.name = in.RequiredString("name", 1, 64);
    if (creating || in.Has("host"))
        c.host = in.RequiredString("host", 1, 253);
    c.port = static_cast<int>(creating || in.Has("port") ? in.RequiredInt("port", 1, 65535) : c.port);
    c.country = in.OptionalString("country", c.country, 2);
    c.sni = in.OptionalString("sni", c.sni, 253);
    c.udpOverTcp = in.OptionalBool("udpOverTcp", c.udpOverTcp);
    c.enable = in.OptionalBool("enable", c.enable);
    c.minTunnels = static_cast<int>(in.OptionalInt("minTunnels", c.minTunnels, 1, 64));
    c.maxTunnels = static_cast<int>(in.OptionalInt("maxTunnels", c.maxTunnels, 1, 64));
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return false;
    }
    if (!IsHost(c.host)) {
        call->Fail(400, "'host' must be a domain name or an IP address, without a scheme, port or path");
        return false;
    }
    std::transform(c.country.begin(), c.country.end(), c.country.begin(), [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    if (!c.country.empty() && (c.country.size() != 2 || !std::isalpha(static_cast<unsigned char>(c.country[0])) || !std::isalpha(static_cast<unsigned char>(c.country[1])))) {
        call->Fail(400, "'country' must be a two letter country code such as DE (or empty)");
        return false;
    }
    if (!c.sni.empty() && !IsHost(c.sni)) {
        call->Fail(400, "'sni' must be a domain name (or empty)");
        return false;
    }
    if (c.minTunnels > c.maxTunnels) {
        call->Fail(400, "'minTunnels' cannot be more than 'maxTunnels'");
        return false;
    }

    const JsonValue &protocols = call->body.Get("protocols");
    if (creating || call->body.Has("protocols")) {
        if (!protocols.IsArray() || protocols.Size() == 0 || protocols.Size() > 2) {
            call->Fail(400, "'protocols' must be a list with 'tcp' and / or 'tls'");
            return false;
        }
        std::vector<std::string> list;
        for (size_t i = 0; i < protocols.Size(); ++i) {
            const std::string &p = protocols.At(i).AsString();
            if ((p != "tcp" && p != "tls") || std::find(list.begin(), list.end(), p) != list.end()) {
                call->Fail(400, "'protocols' can hold 'tcp' and 'tls', each once");
                return false;
            }
            list.push_back(p);
        }
        c.protocols = list;
    }

    // The header: {"format": "text" | "hex" | "base64", "value": "..."}; "text" understands \r \n \t \0 \\ and \xHH. null / "" = none.
    if (call->body.Has("header")) {
        const JsonValue &header = call->body.Get("header");
        std::string bytes, error;
        if (header.IsNull()) {
            // no header
        } else if (header.IsObject()) {
            const std::string format = header.Get("format").AsString();
            const std::string &value = header.Get("value").AsString();
            if (!header.Get("value").IsString() && !header.Get("value").IsNull()) {
                call->Fail(400, "'header.value' must be text");
                return false;
            }
            if (value.size() > kMaxHeaderBytes * 4 + 16) {
                call->Fail(400, "The header is too long (at most 4096 bytes)");
                return false;
            }
            if (format == "text") {
                if (!BinaryText::Unescape(value, bytes, error)) {
                    call->Fail(400, "'header': " + error);
                    return false;
                }
            } else if (format == "hex") {
                if (!BinaryText::FromHex(value, bytes)) {
                    call->Fail(400, "'header': not a valid hexadecimal text (pairs of digits, spaces allowed)");
                    return false;
                }
            } else if (format == "base64") {
                if (!BinaryText::FromBase64(value, bytes)) {
                    call->Fail(400, "'header': not valid base64");
                    return false;
                }
            } else {
                call->Fail(400, "'header.format' must be 'text', 'hex' or 'base64'");
                return false;
            }
        } else {
            call->Fail(400, "'header' must be an object {format, value} or null");
            return false;
        }
        if (bytes.size() > kMaxHeaderBytes) {
            call->Fail(400, "The header is too long (at most 4096 bytes)");
            return false;
        }
        c.header = bytes;
    }
    return true;
}

bool VpnController::ReadNotice(const std::shared_ptr<ApiCall> &call, VpnNotice &n, bool creating)
{
    InputReader in(call->body);
    n.title = in.OptionalString("title", n.title, 128);
    if (creating || in.Has("body")) {
        n.body = in.OptionalMultilineString("body", n.body, kMaxNoticeBody);
        if (in.Ok() && n.body.find_first_not_of(" \t\r\n") == std::string::npos)
            n.body.clear();
    }
    n.direction = in.OptionalString("direction", n.direction, 8);
    n.maxViews = static_cast<int>(in.OptionalInt("maxViews", n.maxViews, 0, 1000));
    n.enable = in.OptionalBool("enable", n.enable);
    const int64_t year2100 = 4102444800ll;
    n.startsAt = in.OptionalInt("startsAt", n.startsAt, 0, year2100);
    n.endsAt = in.OptionalInt("endsAt", n.endsAt, 0, year2100);
    if (!in.Ok()) {
        call->Fail(400, in.Error());
        return false;
    }
    if (n.body.empty()) {
        call->Fail(400, "The notice needs a text");
        return false;
    }
    if (n.direction != "auto" && n.direction != "rtl" && n.direction != "ltr") {
        call->Fail(400, "'direction' must be 'auto', 'rtl' or 'ltr'");
        return false;
    }
    if (n.endsAt != 0 && n.startsAt != 0 && n.endsAt <= n.startsAt) {
        call->Fail(400, "'endsAt' must be after 'startsAt'");
        return false;
    }
    return true;
}

void VpnController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;
    auto owner = [](const std::shared_ptr<ApiCall> &call) { return call->session->ownerId; };

    router.Get("/api/vpn", Access::Owner, [this](const std::shared_ptr<ApiCall> &call) { ListAll(call); });

    router.Put("/api/vpn/settings", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        const int64_t ownerId = owner(call);
        m_vpn.GetSettings(ownerId, [this, call, ownerId](RepositoryResult<VpnSettings> &&current) {
            if (!current.ok) {
                ApiErrors::FromRepository(call, current.error);
                return;
            }
            VpnSettings settings = current.value;
            settings.ownerId = ownerId;
            if (!ReadSettings(call, settings))
                return;
            settings.updatedAt = static_cast<int64_t>(std::time(nullptr));
            m_vpn.SaveSettings(settings, [call, settings](RepositoryResult<int64_t> &&saved) {
                if (!saved.ok) {
                    ApiErrors::FromRepository(call, saved.error);
                    return;
                }
                call->Ok(VpnJson::SettingsPanel(settings));
            });
        });
    });

    // ---------------------------------------------------------------- configs
    router.Get("/api/vpn/configs", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        m_vpn.ListConfigs(owner(call), false, [call](RepositoryResult<std::vector<VpnConfig>> &&list) {
            if (!list.ok) {
                ApiErrors::FromRepository(call, list.error);
                return;
            }
            JsonValue items = JsonValue::MakeArray();
            for (const VpnConfig &c : list.value)
                items.Push(VpnJson::ConfigPanel(c));
            call->Ok(std::move(items));
        });
    });

    router.Post("/api/vpn/configs", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        VpnConfig config;
        config.ownerId = owner(call);
        if (!ReadConfig(call, config, true))
            return;
        m_vpn.CreateConfig(config, [this, call, config](RepositoryResult<int64_t> &&created) {
            if (!created.ok) {
                ApiErrors::FromRepository(call, created.error);
                return;
            }
            m_vpn.FindConfig(config.ownerId, created.value, [call](RepositoryResult<std::optional<VpnConfig>> &&found) {
                if (!found.ok || !found.value) {
                    call->Ok(JsonValue::MakeObject(), 201);
                    return;
                }
                call->Ok(VpnJson::ConfigPanel(*found.value), 201);
            });
        });
    });

    // before "/api/vpn/configs/:id": the fixed word wins
    router.Put("/api/vpn/configs/order", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        const JsonValue &ids = call->body.Get("ids");
        if (!ids.IsArray() || ids.Size() > 1000) {
            call->Fail(400, "'ids' must be a list of config ids");
            return;
        }
        std::vector<int64_t> list;
        for (size_t i = 0; i < ids.Size(); ++i) {
            if (!ids.At(i).IsInt()) {
                call->Fail(400, "'ids' must be a list of config ids");
                return;
            }
            list.push_back(ids.At(i).AsInt());
        }
        m_vpn.SetConfigOrder(owner(call), list, [call](RepositoryResult<int64_t> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            call->Ok();
        });
    });

    router.Get("/api/vpn/configs/:id", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_vpn.FindConfig(owner(call), id, [call](RepositoryResult<std::optional<VpnConfig>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such config");
                return;
            }
            call->Ok(VpnJson::ConfigPanel(*found.value));
        });
    });

    router.Put("/api/vpn/configs/:id", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        const int64_t ownerId = owner(call);
        m_vpn.FindConfig(ownerId, id, [this, call, ownerId](RepositoryResult<std::optional<VpnConfig>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such config");
                return;
            }
            VpnConfig config = *found.value;
            if (!ReadConfig(call, config, false))
                return;
            m_vpn.UpdateConfig(config, [call, config](RepositoryResult<int64_t> &&updated) {
                if (!updated.ok) {
                    ApiErrors::FromRepository(call, updated.error);
                    return;
                }
                call->Ok(VpnJson::ConfigPanel(config));
            });
        });
    });

    router.Delete("/api/vpn/configs/:id", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_vpn.DeleteConfig(owner(call), id, [call](RepositoryResult<int64_t> &&removed) {
            if (!removed.ok) {
                ApiErrors::FromRepository(call, removed.error);
                return;
            }
            if (removed.value == 0) {
                call->Fail(404, "No such config");
                return;
            }
            call->Ok();
        });
    });

    // ---------------------------------------------------------------- notices
    router.Get("/api/vpn/notices", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        const int64_t ownerId = owner(call);
        m_vpn.ListNotices(ownerId, [this, call, ownerId](RepositoryResult<std::vector<VpnNotice>> &&list) {
            if (!list.ok) {
                ApiErrors::FromRepository(call, list.error);
                return;
            }
            auto notices = std::make_shared<std::vector<VpnNotice>>(std::move(list.value));
            m_vpn.CountNoticeViewers(ownerId, [call, notices](RepositoryResult<std::vector<std::pair<int64_t, int64_t>>> &&viewers) {
                JsonValue items = JsonValue::MakeArray();
                for (const VpnNotice &n : *notices) {
                    int64_t count = 0;
                    if (viewers.ok)
                        for (const auto &v : viewers.value)
                            if (v.first == n.id)
                                count = v.second;
                    items.Push(VpnJson::NoticePanel(n, count));
                }
                call->Ok(std::move(items));
            });
        });
    });

    router.Post("/api/vpn/notices", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        VpnNotice notice;
        notice.ownerId = owner(call);
        if (!ReadNotice(call, notice, true))
            return;
        m_vpn.CreateNotice(notice, [this, call, notice](RepositoryResult<int64_t> &&created) {
            if (!created.ok) {
                ApiErrors::FromRepository(call, created.error);
                return;
            }
            m_vpn.FindNotice(notice.ownerId, created.value, [call](RepositoryResult<std::optional<VpnNotice>> &&found) {
                if (!found.ok || !found.value) {
                    call->Ok(JsonValue::MakeObject(), 201);
                    return;
                }
                call->Ok(VpnJson::NoticePanel(*found.value, 0), 201);
            });
        });
    });

    router.Put("/api/vpn/notices/:id", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        const int64_t ownerId = owner(call);
        m_vpn.FindNotice(ownerId, id, [this, call](RepositoryResult<std::optional<VpnNotice>> &&found) {
            if (!found.ok) {
                ApiErrors::FromRepository(call, found.error);
                return;
            }
            if (!found.value) {
                call->Fail(404, "No such notice");
                return;
            }
            const VpnNotice before = *found.value;
            VpnNotice notice = before;
            if (!ReadNotice(call, notice, false))
                return;
            // a changed text, title or number of views starts the counting again for everybody
            const bool reset = notice.body != before.body || notice.title != before.title || notice.maxViews != before.maxViews;
            m_vpn.UpdateNotice(notice, reset, [call, notice](RepositoryResult<int64_t> &&updated) {
                if (!updated.ok) {
                    ApiErrors::FromRepository(call, updated.error);
                    return;
                }
                call->Ok(VpnJson::NoticePanel(notice, 0));
            });
        });
    });

    router.Delete("/api/vpn/notices/:id", Access::Owner, [this, owner](const std::shared_ptr<ApiCall> &call) {
        int64_t id = 0;
        if (!call->ParamInt("id", id)) {
            call->Fail(400, "Bad id");
            return;
        }
        m_vpn.DeleteNotice(owner(call), id, [call](RepositoryResult<int64_t> &&removed) {
            if (!removed.ok) {
                ApiErrors::FromRepository(call, removed.error);
                return;
            }
            if (removed.value == 0) {
                call->Fail(404, "No such notice");
                return;
            }
            call->Ok();
        });
    });
}

void VpnController::ListAll(const std::shared_ptr<ApiCall> &call)
{
    const int64_t ownerId = call->session->ownerId;
    m_vpn.GetSettings(ownerId, [this, call, ownerId](RepositoryResult<VpnSettings> &&settings) {
        if (!settings.ok) {
            ApiErrors::FromRepository(call, settings.error);
            return;
        }
        auto data = std::make_shared<JsonValue>(JsonValue::MakeObject());
        data->Set("settings", VpnJson::SettingsPanel(settings.value));
        m_vpn.ListConfigs(ownerId, false, [this, call, ownerId, data](RepositoryResult<std::vector<VpnConfig>> &&configs) {
            if (!configs.ok) {
                ApiErrors::FromRepository(call, configs.error);
                return;
            }
            JsonValue items = JsonValue::MakeArray();
            for (const VpnConfig &c : configs.value)
                items.Push(VpnJson::ConfigPanel(c));
            data->Set("configs", std::move(items));
            m_vpn.ListNotices(ownerId, [this, call, ownerId, data](RepositoryResult<std::vector<VpnNotice>> &&notices) {
                if (!notices.ok) {
                    ApiErrors::FromRepository(call, notices.error);
                    return;
                }
                auto list = std::make_shared<std::vector<VpnNotice>>(std::move(notices.value));
                m_vpn.CountNoticeViewers(ownerId, [call, data, list](RepositoryResult<std::vector<std::pair<int64_t, int64_t>>> &&viewers) {
                    JsonValue items = JsonValue::MakeArray();
                    for (const VpnNotice &n : *list) {
                        int64_t count = 0;
                        if (viewers.ok)
                            for (const auto &v : viewers.value)
                                if (v.first == n.id)
                                    count = v.second;
                        items.Push(VpnJson::NoticePanel(n, count));
                    }
                    data->Set("notices", std::move(items));
                    call->Ok(std::move(*data));
                });
            });
        });
    });
}

} // namespace mikrobase
