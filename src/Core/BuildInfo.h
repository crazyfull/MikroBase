#ifndef MIKROBASE_BUILDINFO_H
#define MIKROBASE_BUILDINFO_H

#include <string>

#define MIKROBASE_VERSION_MAJOR 1
#define MIKROBASE_VERSION_MINOR 8
#define MIKROBASE_VERSION_PATCH 2

namespace mikrobase {

// Version and linked-library information of the running binary.
class BuildInfo
{
public:
    static std::string AppVersion();
    static std::string SqliteVersion();
    static std::string PostgresClientVersion();
    static std::string Describe();
};

} // namespace mikrobase

#endif // MIKROBASE_BUILDINFO_H
