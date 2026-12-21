#include "obfuscate.h"

#include <cstdio>

int main() {
    {
        auto endpoint = OBFUSCATE("/v1/mobile/session");
        std::printf("Endpoint: %s\n", endpoint.get());
    }

    {
        auto feature_id = OBFUSCATE_KEY(
                "mobile-feature-check",
                0x13579BDF2468ACE0ULL,
                0x0FEDCBA987654321ULL);
        std::printf("Feature: %s\n", feature_id.get());
    }

    ay::initialize_obfuscator();
    return 0;
}
