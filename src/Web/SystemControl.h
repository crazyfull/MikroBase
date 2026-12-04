#ifndef MIKROBASE_SYSTEMCONTROL_H
#define MIKROBASE_SYSTEMCONTROL_H

#include <atomic>
#include <string>

#include "Core/StartupConfig.h"
#include "Database/Database.h"

namespace mikrobase {

// What the web API may ask of the process itself (implemented by Application): the database switch.
class SystemControl
{
public:
    virtual ~SystemControl() = default;

    virtual Database &CurrentDatabase() = 0;
    virtual const StartupConfig &Config() const = 0;
    // The folder of the configuration file (certificates pasted in the panel are stored below it).
    virtual std::string ConfigDirectory() const = 0;
    // Writes the start-up configuration file.
    virtual bool SaveConfig(const StartupConfig &config, std::string &error) = 0;
    // Stops RADIUS (no more writes of accounting) / starts it again. Blocking; not from the reactor thread.
    virtual void Quiesce() = 0;
    virtual void Resume() = 0;
    // Shuts everything down cleanly and starts the executable again with the same arguments.
    virtual void Restart() = 0;
    // While true the web API refuses everything that changes data (503).
    std::atomic<bool> maintenance{false};
};

} // namespace mikrobase

#endif // MIKROBASE_SYSTEMCONTROL_H
