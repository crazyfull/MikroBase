#include "DatabaseTables.h"

namespace mikrobase {

// parents before children
const std::vector<DatabaseTable> &DatabaseTables()
{
    static const std::vector<DatabaseTable> tables = {
        {"owners", {"id", "username", "password_hash", "name", "enable", "is_main", "default_password", "created_at",
                    "clean_days"}, true, "id = ?"},
        // addresses belong to the server (they are unique over all owners): copied with a whole database only
        {"owner_sites", {"id", "owner_id", "kind", "host", "path", "created_at"}, true, nullptr},
        {"member_traffic", {"id", "owner_id", "period_start", "period_end", "download_bytes", "upload_bytes"}, true, "owner_id = ?"},
        {"radius_stats", {"bucket", "owner_id", "auth_requests", "auth_accepts", "auth_rejects", "acct_requests", "bad_requests",
                          "download_bytes", "upload_bytes"}, false, "owner_id = ?"},
        {"client_stats", {"bucket", "owner_id", "platform", "os_version", "app_version", "core_version", "requests"}, false, "owner_id = ?"},
        {"profiles", {"id", "owner_id", "name", "name_for_users", "validity_seconds", "start_with", "download_limit",
                      "upload_limit", "total_limit", "rate_limit"}, true, "owner_id = ?"},
        {"users", {"id", "owner_id", "username", "password", "shared_users", "enable", "description", "phone", "email", "telegram",
                  "total_download", "total_upload", "total_uptime", "created_at"}, true, "owner_id = ?"},
        {"vpn_settings", {"owner_id", "dns", "refresh_minutes", "reconnect_delay_seconds", "updated_at"}, false, "owner_id = ?"},
        {"vpn_configs", {"id", "owner_id", "name", "host", "port", "country", "protocols", "sni", "header", "udp_over_tcp",
                         "min_tunnels", "max_tunnels", "sort_order", "enable", "created_at", "updated_at"}, true, "owner_id = ?"},
        {"vpn_notices", {"id", "owner_id", "title", "body", "direction", "max_views", "enable", "starts_at", "ends_at",
                         "created_at", "updated_at"}, true, "owner_id = ?"},
        {"routers", {"id", "owner_id", "name", "address", "secret", "coa_port", "coa_secret", "enable"}, true, "owner_id = ?"},
        {"user_profiles", {"id", "user_id", "profile_id", "status", "assigned_at", "started_at", "expires_at", "ended_at",
                           "download_remaining", "upload_remaining", "total_remaining"}, true, "user_id IN (SELECT id FROM users WHERE owner_id = ?)"},
        {"router_stats", {"router_id", "auth_requests", "auth_accepts", "auth_rejects", "acct_requests", "bad_requests", "reset_at"}, false, "router_id IN (SELECT id FROM routers WHERE owner_id = ?)"},
        {"vpn_notice_views", {"notice_id", "user_id", "views", "last_at"}, false, "notice_id IN (SELECT id FROM vpn_notices WHERE owner_id = ?)"},
        {"sessions", {"id", "owner_id", "user_id", "router_id", "username", "acct_session_id", "framed_ip",
                      "calling_station_id", "started_at", "last_update", "ended_at", "download_bytes", "upload_bytes",
                      "terminate_cause", "active"}, true, "owner_id = ?"},
        {"settings", {"name", "value"}, false, nullptr},
    };
    return tables;
}

} // namespace mikrobase
