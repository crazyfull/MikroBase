#include "DatabaseSeeder.h"

#include <ctime>
#include <utility>
#include <vector>

#include "Security/PasswordHasher.h"
#include "SettingKeys.h"

namespace mikrobase {

bool DatabaseSeeder::Seed(std::string &error)
{
    DatabaseResult owners = m_database.Execute(DatabaseStatement("SELECT COUNT(*) AS n FROM owners"));
    if (!owners.Ok()) {
        error = owners.Error();
        return false;
    }

    if (owners.At(0, "n").AsInt64() == 0) {
        const std::string hash = PasswordHasher::Hash("admin");
        if (hash.empty()) {
            error = "cannot hash the default owner password";
            return false;
        }
        DatabaseResult created = m_database.Execute(DatabaseStatement(
            "INSERT INTO owners(username, password_hash, name, enable, is_main, default_password, created_at) "
            "VALUES(?, ?, ?, 1, 1, 1, ?)",
            {"admin", hash, "Main owner", static_cast<int64_t>(std::time(nullptr))}));
        if (!created.Ok()) {
            error = "cannot create the main owner: " + created.Error();
            return false;
        }
    }

    const std::vector<std::pair<const char *, const char *>> defaults = {
        {SettingKeys::AuthPort, "1812"},
        {SettingKeys::AcctPort, "1813"},
        {SettingKeys::CoaPort, "3799"},
        {SettingKeys::WebPort, "8080"},
        {SettingKeys::InterimSeconds, "60"},
        {SettingKeys::SessionKeepDays, "90"},
        {SettingKeys::WebSessionMinutes, "10080"},
        {SettingKeys::MaxSessionsPerUser, "100"},
    };
    for (const auto &setting : defaults) {
        DatabaseResult stored = m_database.Execute(DatabaseStatement(
            "INSERT INTO settings(name, value) VALUES(?, ?) ON CONFLICT(name) DO NOTHING",
            {setting.first, setting.second}));
        if (!stored.Ok()) {
            error = std::string("cannot store the setting ") + setting.first + ": " + stored.Error();
            return false;
        }
    }
    return true;
}

} // namespace mikrobase
