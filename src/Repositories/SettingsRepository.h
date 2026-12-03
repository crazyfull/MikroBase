#ifndef MIKROBASE_SETTINGSREPOSITORY_H
#define MIKROBASE_SETTINGSREPOSITORY_H

#include <map>
#include <optional>
#include <string>

#include "RepositoryBase.h"

namespace mikrobase {

// The settings table: name / value pairs (see SettingKeys).
class SettingsRepository : private RepositoryBase
{
public:
    explicit SettingsRepository(Database &database) : RepositoryBase(database) {}

    void Get(const std::string &name, RepositoryCallback<std::optional<std::string>> callback);
    void GetAll(RepositoryCallback<std::map<std::string, std::string>> callback);

    // Inserts or replaces. The callback value is the number of rows written (1).
    void Set(const std::string &name, const std::string &value, RepositoryCallback<int64_t> callback);
};

} // namespace mikrobase

#endif // MIKROBASE_SETTINGSREPOSITORY_H
