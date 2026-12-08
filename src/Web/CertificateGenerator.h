#ifndef MIKROBASE_CERTIFICATEGENERATOR_H
#define MIKROBASE_CERTIFICATEGENERATOR_H

#include <string>

namespace mikrobase {

// A self-signed certificate and its private key as PEM text (ECDSA P-256, SHA-256). `host` is a name or an IP address;
// it goes into the CN and the subjectAltName, together with localhost. false + error on failure.
bool GenerateSelfSignedCertificate(const std::string &host, int days, std::string &certPem, std::string &keyPem, std::string &error);

} // namespace mikrobase

#endif // MIKROBASE_CERTIFICATEGENERATOR_H
