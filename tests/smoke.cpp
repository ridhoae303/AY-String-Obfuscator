#include "obfuscate.h"

#include <atomic>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

namespace {

bool test_default_macro() {
    auto value = OBFUSCATE("hello-from-ay");
    return std::strcmp(value.get(), "hello-from-ay") == 0;
}

bool test_keyed_macro() {
    auto value = OBFUSCATE_KEY(
            "keyed-string",
            0x13579BDF2468ACE0ULL,
            0x0FEDCBA987654321ULL);
    return std::strcmp(value.get(), "keyed-string") == 0;
}

bool test_empty_literal() {
    auto value = OBFUSCATE("");
    return std::strcmp(value.get(), "") == 0;
}

bool test_repeated_access() {
    for (int i = 0; i < 100; ++i) {
        auto value = OBFUSCATE("repeat-access");
        if (std::strcmp(value.get(), "repeat-access") != 0) {
            return false;
        }
    }
    return true;
}

bool read_shared_call_site() {
    auto value = OBFUSCATE("shared-call-site-thread-test");
    return std::strcmp(value.get(), "shared-call-site-thread-test") == 0;
}

bool test_concurrent_access() {
    const int thread_count = 8;
    const int iterations = 250;
    std::atomic<bool> okay(true);
    std::vector<std::thread> workers;
    workers.reserve(thread_count);

    for (int i = 0; i < thread_count; ++i) {
        workers.push_back(std::thread([&okay]() {
            for (int j = 0; j < iterations; ++j) {
                if (!read_shared_call_site()) {
                    okay.store(false);
                    return;
                }
            }
        }));
    }

    for (std::size_t i = 0; i < workers.size(); ++i) {
        workers[i].join();
    }
    return okay.load();
}

} // namespace

int main() {
    if (!test_default_macro()) {
        std::cerr << "default macro round-trip failed\n";
        return 1;
    }
    if (!test_keyed_macro()) {
        std::cerr << "keyed macro round-trip failed\n";
        return 1;
    }
    if (!test_empty_literal()) {
        std::cerr << "empty literal round-trip failed\n";
        return 1;
    }
    if (!test_repeated_access()) {
        std::cerr << "repeated access failed\n";
        return 1;
    }
    if (!test_concurrent_access()) {
        std::cerr << "concurrent access failed\n";
        return 1;
    }

    std::cout << "All AY String Obfuscator smoke tests passed.\n";
    return 0;
}
