#ifndef MIKROBASE_PASSWORDVERIFIER_H
#define MIKROBASE_PASSWORDVERIFIER_H

#include <cstdint>
#include <string>

#include "EZMSCHAP.h"
#include "RadiusPacket.h"

namespace mikrobase {

// Checks the password of an Access-Request: PAP, CHAP, MS-CHAPv1 and MS-CHAPv2 (user passwords are stored in clear text).
class PasswordVerifier
{
public:
    enum class Method { None, Pap, Chap, MsChapV1, MsChapV2 };

    struct Result
    {
        bool ok = false;
        Method method = Method::None;
        uint8_t msIdent = 0;             // MS-CHAP identifier (needed for MS-CHAP-Error)
        EZMSCHAPv2Result v2;             // MS-CHAPv2 proof and MPPE keys when ok
    };

    static Result Verify(RadiusPacket &request, const std::string &password);
};

} // namespace mikrobase

#endif // MIKROBASE_PASSWORDVERIFIER_H
