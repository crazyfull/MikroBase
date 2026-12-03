#include "DatabaseConfig.h"

#include <algorithm>
#include <thread>

namespace mikrobase {

void DatabaseConfig::ApplyDefaults()
{
    const unsigned cpus = std::max(1u, std::thread::hardware_concurrency());

    if (type == DatabaseType::Sqlite) {
        // SQLite (WAL mode) allows one writer at a time and any number of readers.
        writerWorkers = 1;
        if (readerWorkers == 0)
            readerWorkers = std::clamp(cpus, 2u, 4u);
    } else {
        if (writerWorkers == 0)
            writerWorkers = std::clamp(cpus, 2u, 8u);
    }
}

} // namespace mikrobase
