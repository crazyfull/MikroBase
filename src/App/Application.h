#ifndef MIKROBASE_APPLICATION_H
#define MIKROBASE_APPLICATION_H

#include <string>

namespace mikrobase {

// The MikroBase process: opens the database, starts RADIUS and both web servers, runs until SIGINT / SIGTERM.
//   mikrobase [--config <file>] [--version] [--help]
class Application
{
public:
    // Returns the exit code.
    static int Main(int argc, char **argv);
};

} // namespace mikrobase

#endif // MIKROBASE_APPLICATION_H
