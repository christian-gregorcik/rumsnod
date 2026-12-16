#pragma once
// Copy to src/config.h and fill in. config.h is ignored by git.

#define WIFI_SSID "your-network"
#define WIFI_PASS "your-password"

#define NODE_ID "rum-412"
// Printed once by `npm run add-node` on the server. Treat it like a password.
#define NODE_KEY "paste-the-key-here"

#define INGEST_URL "https://ingest.example.com/ingest"

// Root CA that signed the server certificate (PEM). The node refuses to talk
// to a server it cannot verify.
#define INGEST_CA_PEM \
    "-----BEGIN CERTIFICATE-----\n" \
    "...\n" \
    "-----END CERTIFICATE-----\n"
