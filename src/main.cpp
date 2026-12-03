#include <cstdio>
#include <cstring>

#include "Core/BuildInfo.h"

int main(int argc, char **argv)
{
    if (argc > 1 && (std::strcmp(argv[1], "--version") == 0 || std::strcmp(argv[1], "-v") == 0)) {
        std::printf("%s\n", mikrobase::BuildInfo::Describe().c_str());
        return 0;
    }

    // Next steps: database layer (step 1), schema (step 2), RADIUS (step 3), web API + UI (step 4).
    std::printf("%s\n", mikrobase::BuildInfo::Describe().c_str());
    return 0;
}
