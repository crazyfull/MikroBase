#ifndef MIKROBASE_PASSWORDHASHER_H
#define MIKROBASE_PASSWORDHASHER_H

#include <string>

namespace mikrobase {

// Hashing of owner (panel) passwords: PBKDF2-HMAC-SHA256 with a random salt, through BoringSSL.
// Stored form: "pbkdf2-sha256$<iterations>$<salt hex>$<hash hex>".
// (User passwords are not hashed: RADIUS needs them in clear text for CHAP and MS-CHAP.)
class PasswordHasher
{
public:
    static std::string Hash(const std::string &password);
    static bool Verify(const std::string &password, const std::string &stored);

private:
    static const unsigned DefaultIterations = 120000;
};

} // namespace mikrobase

#endif // MIKROBASE_PASSWORDHASHER_H
