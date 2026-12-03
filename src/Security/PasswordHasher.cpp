#include "PasswordHasher.h"

#include <cstdlib>
#include <cstring>
#include <vector>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace mikrobase {

static const size_t SaltSize = 16;
static const size_t HashSize = 32;

static std::string ToHex(const unsigned char *data, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        hex += digits[data[i] >> 4];
        hex += digits[data[i] & 15];
    }
    return hex;
}

static bool FromHex(const std::string &hex, std::vector<unsigned char> &out)
{
    if (hex.size() % 2 != 0)
        return false;
    out.clear();
    for (size_t i = 0; i < hex.size(); i += 2) {
        char pair[3] = {hex[i], hex[i + 1], 0};
        char *end = nullptr;
        const long value = std::strtol(pair, &end, 16);
        if (*end != '\0')
            return false;
        out.push_back(static_cast<unsigned char>(value));
    }
    return true;
}

static bool Pbkdf2(const std::string &password, const unsigned char *salt, size_t saltSize, unsigned iterations,
                   unsigned char *out, size_t outSize)
{
    return PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), salt, saltSize, iterations,
                             EVP_sha256(), outSize, out) == 1;
}

std::string PasswordHasher::Hash(const std::string &password)
{
    unsigned char salt[SaltSize];
    unsigned char hash[HashSize];
    if (RAND_bytes(salt, sizeof(salt)) != 1 || !Pbkdf2(password, salt, sizeof(salt), DefaultIterations, hash, sizeof(hash)))
        return std::string();

    return "pbkdf2-sha256$" + std::to_string(DefaultIterations) + "$" + ToHex(salt, sizeof(salt)) + "$" +
           ToHex(hash, sizeof(hash));
}

bool PasswordHasher::Verify(const std::string &password, const std::string &stored)
{
    // pbkdf2-sha256 $ iterations $ salt $ hash
    const size_t first = stored.find('$');
    const size_t second = first == std::string::npos ? first : stored.find('$', first + 1);
    const size_t third = second == std::string::npos ? second : stored.find('$', second + 1);
    if (third == std::string::npos || stored.compare(0, first, "pbkdf2-sha256") != 0)
        return false;

    const unsigned iterations = static_cast<unsigned>(std::strtoul(stored.substr(first + 1, second - first - 1).c_str(), nullptr, 10));
    std::vector<unsigned char> salt, expected;
    if (iterations == 0 || !FromHex(stored.substr(second + 1, third - second - 1), salt) ||
        !FromHex(stored.substr(third + 1), expected) || expected.empty())
        return false;

    std::vector<unsigned char> actual(expected.size());
    if (!Pbkdf2(password, salt.data(), salt.size(), iterations, actual.data(), actual.size()))
        return false;

    return CRYPTO_memcmp(actual.data(), expected.data(), expected.size()) == 0;
}

} // namespace mikrobase
