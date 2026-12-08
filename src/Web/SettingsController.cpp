#include "SettingsController.h"
#include "Repositories/MetricsRepository.h"

#include <atomic>
#include <map>
#include <mutex>

#include "ApiErrors.h"
#include "Schema/SettingKeys.h"

namespace mikrobase {

namespace {
struct Rule { int64_t minimum; int64_t maximum; };

const std::map<std::string, Rule> &Rules()
{
    static const std::map<std::string, Rule> rules = {
        {SettingKeys::AuthPort, {1, 65535}},
        {SettingKeys::AcctPort, {1, 65535}},
        {SettingKeys::CoaPort, {1, 65535}},
        {SettingKeys::WebPort, {1, 65535}},
        {SettingKeys::InterimSeconds, {10, 3600}},
        {SettingKeys::SessionKeepDays, {0, 3650}},
        {SettingKeys::WebSessionMinutes, {5, 525600}},
        {SettingKeys::MaxSessionsPerUser, {10, 100000}},
        {SettingKeys::StatsRadiusDays, {1, 3650}},
        {SettingKeys::StatsServerDays, {1, 365}},
        {SettingKeys::StatsRadiusInterval, {1, 3600}},
        {SettingKeys::StatsServerInterval, {1, 3600}},
    };
    return rules;
}

struct Writing
{
    std::atomic<int> pending{0};
    std::atomic<bool> failed{false};
    std::string error;
    std::mutex mutex;
};
}

void SettingsController::Register(ApiRouter &router)
{
    using Access = ApiRouter::Access;

    router.Get("/api/settings", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        m_context.settings.GetAll([call](RepositoryResult<std::map<std::string, std::string>> &&result) {
            if (!result.ok) {
                ApiErrors::FromRepository(call, result.error);
                return;
            }
            JsonValue data = JsonValue::MakeObject();
            for (const auto &entry : result.value) {
                if (Rules().count(entry.first))
                    data.Set(entry.first, entry.second);
            }
            call->Ok(std::move(data));
        });
    });

    router.Put("/api/settings", Access::MainOwner, [this](const std::shared_ptr<ApiCall> &call) {
        if (!call->body.IsObject() || call->body.Size() == 0) {
            call->Fail(400, "A JSON object with settings is required");
            return;
        }
        std::vector<std::pair<std::string, std::string>> changes;
        for (const auto &member : call->body.Members()) {
            auto rule = Rules().find(member.first);
            if (rule == Rules().end()) {
                call->Fail(400, "Unknown setting '" + member.first + "'");
                return;
            }
            // numbers are accepted as numbers or as text of digits
            int64_t value = 0;
            if (member.second.IsInt()) {
                value = member.second.AsInt();
            } else if (member.second.IsString() && !member.second.AsString().empty() && member.second.AsString().size() < 10 &&
                       member.second.AsString().find_first_not_of("0123456789") == std::string::npos) {
                value = std::stoll(member.second.AsString());
            } else {
                call->Fail(400, "'" + member.first + "' must be a whole number");
                return;
            }
            if (value < rule->second.minimum || value > rule->second.maximum) {
                call->Fail(400, "'" + member.first + "' must be from " + std::to_string(rule->second.minimum) + " to " +
                                    std::to_string(rule->second.maximum));
                return;
            }
            changes.emplace_back(member.first, std::to_string(value));
        }

        auto writing = std::make_shared<Writing>();
        writing->pending = static_cast<int>(changes.size());
        for (const auto &change : changes) {
            if (change.first == SettingKeys::WebSessionMinutes) {     // applies at once
                const int64_t seconds = std::stoll(change.second) * 60;
                m_context.ownerTokens.SetTtl(seconds);
                m_context.userTokens.SetTtl(seconds);
            }
            if (m_context.metrics && change.first == SettingKeys::StatsRadiusInterval)       // applies at once
                m_context.metrics->SetRadiusInterval(std::stoi(change.second));
            if (m_context.metrics && change.first == SettingKeys::StatsServerInterval)
                m_context.metrics->SetServerInterval(std::stoi(change.second));
            m_context.settings.Set(change.first, change.second, [call, writing](RepositoryResult<int64_t> &&result) {
                if (!result.ok) {
                    std::lock_guard<std::mutex> lock(writing->mutex);
                    if (!writing->failed.exchange(true))
                        writing->error = result.error;
                }
                if (--writing->pending > 0)
                    return;
                if (writing->failed) {
                    ApiErrors::FromRepository(call, writing->error);
                    return;
                }
                JsonValue data = JsonValue::MakeObject();
                data.Set("restartRequired", true);
                call->Ok(std::move(data));
            });
        }
    });
}

} // namespace mikrobase
