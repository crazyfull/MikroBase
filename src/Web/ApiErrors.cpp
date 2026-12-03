#include "ApiErrors.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace mikrobase {

void ApiErrors::FromRepository(const std::shared_ptr<ApiCall> &call, const std::string &error, const std::string &duplicateMessage)
{
    std::string lower = error;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
    if (lower.find("unique") != std::string::npos || lower.find("duplicate") != std::string::npos) {
        call->Fail(409, duplicateMessage);
        return;
    }
    if (lower.find("does not exist") != std::string::npos) {
        call->Fail(404, error);
        return;
    }
    if (lower.find("foreign key") != std::string::npos || lower.find("restrict") != std::string::npos) {
        call->Fail(409, "It is in use");
        return;
    }
    std::fprintf(stderr, "mikrobase: database error: %s\n", error.c_str());
    call->Fail(500, "Database error");
}

} // namespace mikrobase
