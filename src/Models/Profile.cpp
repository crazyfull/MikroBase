#include "Profile.h"

namespace mikrobase {

const char *StartWithName(StartWith value)
{
    return value == StartWith::Assigned ? "assigned" : "first-auth";
}

StartWith ParseStartWith(const std::string &text)
{
    return text == "first-auth" ? StartWith::FirstAuth : StartWith::Assigned;
}

} // namespace mikrobase
