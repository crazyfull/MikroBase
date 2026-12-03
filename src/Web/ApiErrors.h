#ifndef MIKROBASE_APIERRORS_H
#define MIKROBASE_APIERRORS_H

#include <memory>
#include <string>

#include "ApiCall.h"

namespace mikrobase {

// Turns a failed repository call into an answer: a duplicate becomes 409, everything else a plain 500
// (the database message goes to stderr, not to the client).
class ApiErrors
{
public:
    static void FromRepository(const std::shared_ptr<ApiCall> &call, const std::string &error,
                               const std::string &duplicateMessage = "It already exists");
};

} // namespace mikrobase

#endif // MIKROBASE_APIERRORS_H
