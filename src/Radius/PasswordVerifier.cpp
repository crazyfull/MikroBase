#include "PasswordVerifier.h"

#include <cstring>

#include "EZVendor.h"
#include "RadiusAttribute.h"
#include "md5.h"

namespace mikrobase {

static bool ConstantTimeEqual(const std::string &a, const std::string &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

static bool VerifyChap(RadiusPacket &request, const std::string &password)
{
    AttrValue chap = request.getAttribute(CHAP_PASSWORD);
    if (!chap.valid || chap.strValue.size() != 16)
        return false;
    AttrValue challenge = request.getAttribute(CHAP_CHALLENGE);
    std::string challengeBytes = challenge.valid ? challenge.strValue
                                                  : std::string(reinterpret_cast<const char *>(request.getAuthenticator()), D_AUTHENTICATOR_LENGTH);

    std::string buffer;
    buffer.push_back(static_cast<char>(chap.intValue));
    buffer += password;
    buffer += challengeBytes;
    unsigned char digest[16];
    MD5Calc(digest, reinterpret_cast<const unsigned char *>(buffer.data()), static_cast<unsigned>(buffer.size()));
    return ConstantTimeEqual(std::string(reinterpret_cast<char *>(digest), 16), chap.strValue);
}

PasswordVerifier::Result PasswordVerifier::Verify(RadiusPacket &request, const std::string &password)
{
    Result result;

    const EZMSCHAP::Kind kind = EZMSCHAP::Detect(request);
    if (kind == EZMSCHAP::V2) {
        result.method = Method::MsChapV2;
        std::string response;
        if (ezvendor::find(request, D_VENDOR_MICROSOFT, MS_CHAP2_RESPONSE, response) && !response.empty())
            result.msIdent = static_cast<uint8_t>(response[0]);
        result.ok = EZMSCHAP::VerifyV2(request, password, result.v2);
    } else if (kind == EZMSCHAP::V1) {
        result.method = Method::MsChapV1;
        std::string response;
        if (ezvendor::find(request, D_VENDOR_MICROSOFT, MS_CHAP_RESPONSE, response) && !response.empty())
            result.msIdent = static_cast<uint8_t>(response[0]);
        result.ok = EZMSCHAP::VerifyV1(request, password);
    } else if (request.getAttribute(CHAP_PASSWORD).valid) {
        result.method = Method::Chap;
        result.ok = VerifyChap(request, password);
    } else {
        AttrValue pap = request.getAttribute(USER_PASSWORD);
        if (pap.valid) {
            result.method = Method::Pap;
            result.ok = ConstantTimeEqual(pap.strValue, password);
        }
    }
    return result;
}

} // namespace mikrobase
