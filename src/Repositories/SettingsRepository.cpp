#include "SettingsRepository.h"

namespace mikrobase {

void SettingsRepository::Get(const std::string &name, RepositoryCallback<std::optional<std::string>> callback)
{
    QueryOne<std::string>(DatabaseStatement("SELECT value FROM settings WHERE name = ?", {name}),
                          [](const DatabaseResult &result, size_t row) { return result.At(row, 0).AsString(); },
                          std::move(callback));
}

void SettingsRepository::GetAll(RepositoryCallback<std::map<std::string, std::string>> callback)
{
    Run(DatabaseStatement("SELECT name, value FROM settings"), [callback](DatabaseResult &&result) {
        if (!result.Ok()) {
            callback(RepositoryResult<std::map<std::string, std::string>>::Failure(result.Error()));
            return;
        }
        std::map<std::string, std::string> all;
        for (size_t i = 0; i < result.RowCount(); ++i)
            all[result.At(i, "name").AsString()] = result.At(i, "value").AsString();
        callback(RepositoryResult<std::map<std::string, std::string>>::Success(std::move(all)));
    });
}

void SettingsRepository::Set(const std::string &name, const std::string &value, RepositoryCallback<int64_t> callback)
{
    ExecuteForCount(DatabaseStatement("INSERT INTO settings(name, value) VALUES(?, ?) "
                                      "ON CONFLICT(name) DO UPDATE SET value = excluded.value",
                                      {name, value}),
                    std::move(callback));
}

} // namespace mikrobase
