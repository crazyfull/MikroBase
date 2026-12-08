#include "CertificateGenerator.h"

#include <arpa/inet.h>
#include <memory>

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

namespace mikrobase {

namespace {

template <typename T, void (*Free)(T *)>
struct Deleter { void operator()(T *p) const { if (p) Free(p); } };

std::string Pem(BIO *bio)
{
    char *data = nullptr;
    const long size = BIO_get_mem_data(bio, &data);
    return size > 0 ? std::string(data, static_cast<size_t>(size)) : std::string();
}

bool ValidHost(const std::string &host)
{
    if (host.empty() || host.size() > 253)
        return false;
    for (unsigned char c : host)
        if (!(std::isalnum(c) || c == '.' || c == '-' || c == ':' || c == '_'))
            return false;
    return true;
}

} // namespace

bool GenerateSelfSignedCertificate(const std::string &hostInput, int days, std::string &certPem, std::string &keyPem, std::string &error)
{
    const std::string host = hostInput.empty() ? "localhost" : hostInput;
    if (!ValidHost(host)) {
        error = "The host must be a name or an IP address";
        return false;
    }
    days = days < 1 ? 1 : (days > 36500 ? 36500 : days);
    ERR_clear_error();

    EVP_PKEY *generated = nullptr;
    if (std::unique_ptr<EVP_PKEY_CTX, Deleter<EVP_PKEY_CTX, EVP_PKEY_CTX_free>> context(EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr));
        context && EVP_PKEY_keygen_init(context.get()) == 1 && EVP_PKEY_CTX_set_ec_paramgen_curve_nid(context.get(), NID_X9_62_prime256v1) == 1)
        EVP_PKEY_keygen(context.get(), &generated);
    std::unique_ptr<EVP_PKEY, Deleter<EVP_PKEY, EVP_PKEY_free>> key(generated);
    std::unique_ptr<X509, Deleter<X509, X509_free>> cert(X509_new());
    if (!key || !cert) {
        error = "cannot create the key";
        return false;
    }
    uint8_t serialBytes[8];
    RAND_bytes(serialBytes, sizeof(serialBytes));
    uint64_t serial = 0;
    for (uint8_t b : serialBytes)
        serial = (serial << 8) | b;
    serial &= 0x7fffffffffffffffULL;

    constexpr long OneDay = 24 * 60 * 60;
    X509_NAME *name = X509_get_subject_name(cert.get());
    bool ok = X509_set_version(cert.get(), 2) == 1 && ASN1_INTEGER_set_uint64(X509_get_serialNumber(cert.get()), serial) == 1 &&
              X509_gmtime_adj(X509_getm_notBefore(cert.get()), -OneDay) != nullptr &&
              X509_gmtime_adj(X509_getm_notAfter(cert.get()), days * OneDay) != nullptr &&
              X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>(host.c_str()), -1, -1, 0) == 1 &&
              X509_set_issuer_name(cert.get(), name) == 1 && X509_set_pubkey(cert.get(), key.get()) == 1;
    if (ok) {
        in6_addr v6;
        in_addr v4;
        const bool isIp = inet_pton(AF_INET, host.c_str(), &v4) == 1 || inet_pton(AF_INET6, host.c_str(), &v6) == 1;
        const std::string alt = (isIp ? "IP:" : "DNS:") + host + (host == "localhost" ? "" : ",DNS:localhost");
        X509V3_CTX context;
        X509V3_set_ctx_nodb(&context);
        X509V3_set_ctx(&context, cert.get(), cert.get(), nullptr, nullptr, 0);
        if (X509_EXTENSION *extension = X509V3_EXT_nconf_nid(nullptr, &context, NID_subject_alt_name, alt.c_str())) {
            X509_add_ext(cert.get(), extension, -1);
            X509_EXTENSION_free(extension);
        }
    }
    ok = ok && X509_sign(cert.get(), key.get(), EVP_sha256()) > 0;
    std::unique_ptr<BIO, Deleter<BIO, BIO_free_all>> certBio(BIO_new(BIO_s_mem()));
    std::unique_ptr<BIO, Deleter<BIO, BIO_free_all>> keyBio(BIO_new(BIO_s_mem()));
    ok = ok && certBio && keyBio && PEM_write_bio_X509(certBio.get(), cert.get()) == 1 &&
         PEM_write_bio_PrivateKey(keyBio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) == 1;
    if (!ok) {
        error = "cannot generate the certificate";
        return false;
    }
    certPem = Pem(certBio.get());
    keyPem = Pem(keyBio.get());
    return true;
}

} // namespace mikrobase
